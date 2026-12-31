// particles_gpu.cpp - GPU particle sprite path (W7-6 lane).
//
// Backported from skygfx_plus_expIV src/render/particles_gpu.cpp (m0336 lane,
// ~790 lines). PHASE 1 in this tree: POD ring pool, wake-vertex sampling with
// a per-tick spawn budget, and a once-per-tick age/expire flush. PHASE 2 adds
// the batched sprite draw (revc-10-plan.md M2): the live ring is classified
// into (blend group, texture page) buckets, the translucent groups are sorted
// back-to-front with a counting sort, and every non-empty bucket is drawn as
// one DrawPrimitive from a single dynamic vertex buffer, bracketed by the
// sprite-flush state shield. Everything stays inert unless gpuParticlesEnable
// is on; no hook is installed here.
//
// BACKPORT-TODO (source dependencies this tree does not have yet):
//   * effectsPC.txd harvest - CTxdStore::FindTxdSlot 0x731850 +
//     CTxdStore::GetTxd 0x408340, RwTexDictionarySetCurrent/RwTextureRead
//     (borrowed textures, never destroyed). Until then the batch binds the
//     game's white texture, so every sprite is a soft-coloured quad.
//   * texalpha.h TexAlpha_Classify and texdefs.h TexDefsMissTextureKind
//     (the N3 milky-sprite gate and the N9 fail-closed miss policy).
//   * WakeParticlePS.cso (IDR_WAKEPARTICLEPS) plus its CreateShaders entry
//     and device-reset invalidation. The draw below is the FFP fallback
//     (texture x diffuse, no custom PS); binding the shader later replaces
//     only the stage-0 block.
//   * The wake spawn call site - the source tree calls this from
//     WakeDirectFlush_Draw site 1; this tree has no wake flush hook yet.
//
// Sampling/kinematics are a conservative stand-in for the source body (which
// is not present in this tree): wake verts give position and vertex alpha,
// wind-sea drift gives velocity. They are all confined to this file so the
// later phases can replace them without touching call sites.

#include "particles_gpu.h"
#include "skygfx.h"
#include "rw/gta.h"
#include "statecontract.h"
#include "spriteFlushShield.h"
#include "zstate.h"
#include <excpt.h>
#include <math.h>
#include <string.h>

// Im3D TempBuffer (defined in main.cpp at the fixed SA addresses) - same
// externs waterPipe.cpp:660 uses.
extern DWORD& TempBufferVerticesStored;
extern RwIm3DVertex* TempVertexBuffer;

// Module state (POD, zero-initialised): declared in the header so later
// phases and the debug menu can inspect it.
GpuParticlesState gGpuPart;

// The ring storage: fixed POD array, zero-initialised at load. Never heap.
static GpuParticleInst gPool[GPUPART_MAX_POOL];

// The single dynamic sprite vertex buffer (phase 2). Created lazily on first
// draw, D3DPOOL_MANAGED so a device reset never leaves it stale, released by
// GPUParticles_Shutdown. No other vertex buffer belongs to this module.
static IDirect3DVertexBuffer9 *s_spriteVB = NULL;
static int s_spriteVBQuads = 0;
static IDirect3DDevice9 *s_spriteVBDev = NULL;	// device that created s_spriteVB

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------

// CTimer::m_snTimeInMilliseconds (0xB7CB84) is the game clock in ms. It is
// not exposed through rw/gta.h in this tree, so read the fixed address
// directly - same address-based style as rw/gta.cpp.
static inline DWORD
GameTimeMs(void)
{
	return *(volatile DWORD *)0xB7CB84;
}

// LCG (Numerical Recipes constants): deterministic, no CRT rand state.
static inline DWORD
RngNext(void)
{
	gGpuPart.rng = gGpuPart.rng * 1664525u + 1013904223u;
	return gGpuPart.rng;
}

// 0..1 float from the top 24 bits (exactly representable).
static inline float
RngFloat(void)
{
	return (float)(RngNext() >> 8) * (1.0f / 16777216.0f);
}

// Sane world-space point test: rejects NaN/inf and wild coordinates. SA's
// world spans roughly +-3000 in x/y; the band here is deliberately wide.
static inline bool
VecSane(const RwV3d &p)
{
	const float lim = 6000.0f;
	return p.x > -lim && p.x < lim &&
	       p.y > -lim && p.y < lim &&
	       p.z > -1000.0f && p.z < 2000.0f;
}

// Finite float guard (rejects NaN and +-inf without CRT state). NaN in a
// vertex position/colour propagates as black or garbage triangles in D3D9, so
// every ring/camera value that reaches FxProject or the VB is checked here.
static inline bool
FiniteF(float x)
{
	return x == x && x >= -1.0e30f && x <= 1.0e30f;
}

static inline bool
VecFinite(const RwV3d &v)
{
	return FiniteF(v.x) && FiniteF(v.y) && FiniteF(v.z);
}

// Live gate: config is re-read every entry point so the debug-menu checkbox
// applies on the next spawn/update without a restart (debugmenu_ui.cpp:1260).
// One bounded receipt per activation edge only (never per frame, silent while
// the shipped-off default keeps the gate false).
static bool s_activeLast = false;
static inline bool
Active(void)
{
	bool on = config && config->gpuParticlesEnable &&
	          gGpuPart.inited && gGpuPart.enabled;
	if(on != s_activeLast){
		s_activeLast = on;
		dbglog("[gpu_part] activation=%d enable=%d inited=%d capsOk=%d pool=%d",
		       on ? 1 : 0,
		       (config && config->gpuParticlesEnable) ? 1 : 0,
		       gGpuPart.inited ? 1 : 0, gGpuPart.capsOk ? 1 : 0,
		       gGpuPart.poolCapacity);
	}
	return on;
}

// Ring acquire: returns the next slot (overwriting the oldest when full).
// Never allocates; the cursor is the only bookkeeping.
static GpuParticleInst *
PoolAcquire(void)
{
	int cap = gGpuPart.poolCapacity;
	if(cap <= 0 || cap > GPUPART_MAX_POOL)
		return NULL;
	if(gGpuPart.poolHead < 0 || gGpuPart.poolHead >= cap)
		gGpuPart.poolHead = 0;	// defensive resync; Init always starts at 0
	GpuParticleInst *p = &gPool[gGpuPart.poolHead];
	gGpuPart.poolHead++;
	if(gGpuPart.poolHead >= cap)
		gGpuPart.poolHead = 0;
	if(!p->alive)
		gGpuPart.poolCount++;
	return p;
}

// Ring capacity for this device. Each instance is one quad (2 triangles) in
// the future draw phase, batched into a single DrawPrimitiveUP, so the
// device's primitive budget caps the batch. MaxPrimitiveCount is huge on
// real D3D9 devices; the clamp matters for tiny/emulated ones.
static int
PoolCapacityFromCaps(const D3DCAPS9 &caps)
{
	int cap = GPUPART_DEFAULT_POOL;
	DWORD maxTris = caps.MaxPrimitiveCount;
	if(maxTris > 0 && maxTris / 2 < (DWORD)cap)
		cap = (int)(maxTris / 2);
	if(cap < GPUPART_MIN_POOL)
		cap = GPUPART_MIN_POOL;
	if(cap > GPUPART_MAX_POOL)
		cap = GPUPART_MAX_POOL;
	return cap;
}

// Release a device vertex buffer with a fault fence: a Release on a torn-down
// device must never propagate into the caller (or skip sibling cleanup inside
// a __finally). The caller always severs its own handle BEFORE calling.
static void
ReleaseVBSafe(IDirect3DVertexBuffer9 *vb)
{
	if(!vb)
		return;
	__try{
		vb->Release();
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("gpu_part_vbrel_fault"))
			dbglog("[gpu_part] vertex buffer Release FAULT code=0x%08X",
			       GetExceptionCode());
	}
}

// ---------------------------------------------------------------------------
// device capability probe
// ---------------------------------------------------------------------------

// SM3.0 only (ps_3_0 / vs_3_0) - same preflight doctrine as
// normalmap.cpp:320. Never touches the device when it is not there yet.
bool
GPUParticles_ProbeCaps(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev){
		gGpuPart.capsOk = false;
		return false;
	}

	D3DCAPS9 caps;
	HRESULT hr = E_FAIL;
	bool probed = false;
	// SEH fence: a torn-down / faulting device must not propagate out of the
	// caps probe. POD-only locals (C2712-safe).
	__try{
		hr = dev->GetDeviceCaps(&caps);
		probed = true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		hr = E_FAIL;
		probed = false;
	}
	if(!probed || FAILED(hr)){
		gGpuPart.capsOk = false;
		return false;
	}

	gGpuPart.vsVersion = caps.VertexShaderVersion;
	gGpuPart.psVersion = caps.PixelShaderVersion;
	gGpuPart.capsOk = caps.VertexShaderVersion >= D3DVS_VERSION(3, 0) &&
	                 caps.PixelShaderVersion >= D3DPS_VERSION(3, 0);
	if(gGpuPart.capsOk)
		gGpuPart.poolCapacity = PoolCapacityFromCaps(caps);
	return gGpuPart.capsOk;
}

// ---------------------------------------------------------------------------
// lifecycle
// ---------------------------------------------------------------------------

void
GPUParticles_Init(void)
{
	if(gGpuPart.inited)
		return;

	// Stable-config rule: gated off ships inert - no device traffic at all.
	// Deliberately not latched, so enabling the INI later can still init.
	if(!config || !config->gpuParticlesEnable)
		return;

	if(!GPUParticles_ProbeCaps()){
		dbglog("[gpu_part] device lacks VS/PS 3.0 (vs=%08x ps=%08x) - disabled",
		       (unsigned)gGpuPart.vsVersion, (unsigned)gGpuPart.psVersion);
		return;
	}

	// Pool sizing happens here only; the spawn path just moves the cursor.
	gGpuPart.poolHead = 0;
	gGpuPart.poolCount = 0;
	gGpuPart.spawnTick = 0;
	gGpuPart.spawnBudget = 0;
	gGpuPart.lastTick = 0;
	gGpuPart.spawnTotal = 0;
	gGpuPart.spawnDropped = 0;
	gGpuPart.rng = 0x9E3779B9u;	// fixed LCG seed, no CRT rand state
	gGpuPart.drawCalls = 0;
	gGpuPart.quadsDrawn = 0;
	gGpuPart.bucketsUsed = 0;
	gGpuPart.drawSkipped = 0;
	gGpuPart.lastDrawTick = 0;
	gGpuPart.enabled = true;
	gGpuPart.inited = true;
	dbglog("[gpu_part] init: vs=%08x ps=%08x pool=%d (phase 1, no hooks)",
	       (unsigned)gGpuPart.vsVersion, (unsigned)gGpuPart.psVersion,
	       gGpuPart.poolCapacity);
}

void
GPUParticles_Shutdown(void)
{
	// Drop module state: the sprite VB below is the only device object owned
	// here; borrowed textures (effectsPC.txd / gpWhiteTexture) are never
	// touched.
	gGpuPart.enabled = false;
	gGpuPart.inited = false;
	gGpuPart.poolCount = 0;
	gGpuPart.poolHead = 0;
	gGpuPart.poolCapacity = 0;
	gGpuPart.spawnTick = 0;
	gGpuPart.spawnBudget = 0;
	gGpuPart.lastTick = 0;
	gGpuPart.drawCalls = 0;
	gGpuPart.quadsDrawn = 0;
	gGpuPart.bucketsUsed = 0;
	gGpuPart.drawSkipped = 0;
	gGpuPart.lastDrawTick = 0;

	// Drop the module's vertex buffer (a device-owned object; never a game
	// texture). Sever the pointer BEFORE the Release and fence the COM call
	// (fenced helper: C2702) so a fault on a torn-down device cannot leave a
	// stale handle or skip the ring clear below.
	IDirect3DVertexBuffer9 *vb = s_spriteVB;
	s_spriteVB = NULL;
	s_spriteVBQuads = 0;
	s_spriteVBDev = NULL;
	ReleaseVBSafe(vb);

	// Clear the ring so a later Init starts empty (bounded, POD only).
	for(int i = 0; i < GPUPART_MAX_POOL; i++)
		gPool[i].alive = 0;
}

// ---------------------------------------------------------------------------
// wake particle entry points
// ---------------------------------------------------------------------------

void
GPUParticles_WakeSpawnFromTempBuffer(int site)
{
	if(!Active())
		return;
	if(site != 1)			// site 2 = remainder pass, no spawn
		return;

	// Same buffer sanity band the source applies before sampling: the shared
	// Im3D TempBuffer holds at most 4096 vertices (water_body.cpp uses the
	// same bound; the index list is the 0xC4B958..0xC4D958 half, vertices
	// start at 0xC4D958 with a 36-byte RwIm3DVertex stride).
	DWORD nVerts = TempBufferVerticesStored;
	RwIm3DVertex *verts = TempVertexBuffer;
	if(!verts || nVerts == 0 || nVerts > 4096)
		return;

	// Per-tick spawn budget, shared by every wake segment this tick.
	DWORD now = GameTimeMs();
	if(now != gGpuPart.spawnTick){
		gGpuPart.spawnTick = now;
		gGpuPart.spawnBudget = GPUPART_SPAWN_PER_TICK;
	}
	if(gGpuPart.spawnBudget <= 0)
		return;

	// Wind-sea drift shared by every spawn this flush. CWeather__Wind is a
	// speed, WindDir a direction - normalise with an epsilon guard.
	float wx = CWeather__WindDir.x;
	float wy = CWeather__WindDir.y;
	float wl = sqrtf(wx * wx + wy * wy);
	if(wl > 1e-6f){
		wx /= wl;
		wy /= wl;
	}else{
		wx = 1.0f;
		wy = 0.0f;
	}
	float wind = CWeather__Wind;
	if(!(wind >= 0.0f))		// also rejects NaN
		wind = 0.0f;
	if(wind > 40.0f)
		wind = 40.0f;

	// Walk the buffer from a random offset, one candidate vert per spawn,
	// until the budget is spent. Quads/triangles repeat positions, but the
	// budget (<= 3) keeps the pool from being flooded by one polygon.
	DWORD start = RngNext() % nVerts;
	for(DWORD k = 0; k < nVerts && gGpuPart.spawnBudget > 0; k++){
		RwIm3DVertex &v = verts[(start + k) % nVerts];
		if(!VecSane(v.objVertex)){
			gGpuPart.spawnDropped++;
			continue;
		}

		GpuParticleInst *p = PoolAcquire();
		if(!p)
			break;

		// Vertex alpha scales size when the wake geometry carries it;
		// zero alpha means "unset", not "invisible", so keep full size.
		float a = (float)((v.color >> 24) & 0xFF) * (1.0f / 255.0f);
		if(a <= 0.0f)
			a = 1.0f;

		p->posx = v.objVertex.x + (RngFloat() - 0.5f) * 0.6f;
		p->posy = v.objVertex.y + (RngFloat() - 0.5f) * 0.6f;
		p->posz = v.objVertex.z + 0.05f + RngFloat() * 0.1f;
		float drift = 0.15f + wind * 0.02f;
		p->velx = wx * drift + (RngFloat() - 0.5f) * 0.4f;
		p->vely = wy * drift + (RngFloat() - 0.5f) * 0.4f;
		p->velz = 0.1f + RngFloat() * 0.2f;
		p->age = 0.0f;
		p->life = 1.0f + RngFloat() * 1.5f;
		p->size = (0.2f + RngFloat() * 0.35f) * (0.5f + 0.5f * a);
		p->seed = RngFloat();
		p->spawnMs = now;

		// Draw classification (phase 2). Carry the source colour; unset
		// channels become white/opaque rather than black/transparent. The
		// alpha band picks the blend group: premultiplied additive for the
		// bright foam, alpha for the faint fringe.
		DWORD c = v.color;
		if((c & 0x00FFFFFF) == 0)
			c |= 0x00FFFFFF;
		if((c & 0xFF000000) == 0)
			c |= 0xFF000000;
		p->tint = c;
		p->blendGroup = (a >= 0.66f) ? GPUFX_BLEND_ADDITIVE
		              : (a >= 0.33f) ? GPUFX_BLEND_ALPHA_ADD
		              :                GPUFX_BLEND_ALPHA;
		p->texPage = 0;

		p->alive = 1;

		gGpuPart.spawnBudget--;
		gGpuPart.spawnTotal++;
	}
}

void
GPUParticles_FrameFlush(const char *tag)
{
	(void)tag;
	if(!Active())
		return;
	if(gGpuPart.poolCount <= 0)
		return;

	// Once-per-game-tick latch: several flush calls per frame update once.
	DWORD now = GameTimeMs();
	if(now == gGpuPart.lastTick)
		return;
	gGpuPart.lastTick = now;

	// CTimer__ms_fTimeStep is in milliseconds and reads 0 while paused
	// (motion_fx.cpp:102). Clamp a stalled frame so nothing jumps or NaNs.
	float dtMs = CTimer__ms_fTimeStep;
	if(!(dtMs > 0.0f))
		return;
	if(dtMs > 100.0f)
		dtMs = 100.0f;
	float dt = dtMs * 0.001f;

	float damp = 1.0f - 0.5f * dt;
	if(damp < 0.0f)
		damp = 0.0f;

	int live = 0;
	int cap = gGpuPart.poolCapacity;
	if(cap > GPUPART_MAX_POOL)
		cap = GPUPART_MAX_POOL;
	for(int i = 0; i < cap; i++){
		GpuParticleInst *p = &gPool[i];
		if(!p->alive)
			continue;

		p->age += dt;
		if(p->age >= p->life){
			p->alive = 0;
			continue;
		}

		p->velx *= damp;
		p->vely *= damp;
		p->velz *= damp;
		p->posx += p->velx * dt;
		p->posy += p->vely * dt;
		p->posz += p->velz * dt;
		// Finite guard: a corrupted/NaN slot is expired instead of feeding
		// garbage positions or a NaN depth key into the batch.
		if(!FiniteF(p->age) || !FiniteF(p->life) ||
		   !FiniteF(p->posx) || !FiniteF(p->posy) || !FiniteF(p->posz) ||
		   !FiniteF(p->velx) || !FiniteF(p->vely) || !FiniteF(p->velz)){
			p->alive = 0;
			continue;
		}
		live++;
	}
	gGpuPart.poolCount = live;

	// Phase 2: draw the live ring. Same once-per-tick latch as the update
	// above, so the batch is built at most once per game tick.
	GPUParticles_Render("frameflush");
}

// ---------------------------------------------------------------------------
// phase 2: batched sprite draw
// ---------------------------------------------------------------------------
//
// One pass = collect -> classify -> sort -> batch -> draw:
//   * Every live ring instance is classified into a (blend group, texture
//     page) bucket (GPUPART_BUCKETS). The wake source fills only page 0 with
//     three groups today; the table is what the merged stack grows into.
//   * Translucent groups (ALPHA, ALPHA_ADD) are sorted back-to-front with a
//     stable counting sort over GPUPART_DEPTH_BUCKETS depth keys
//     (revc-09-merge.md section 6.2). Additive/opaque groups keep emission
//     order - they are order-independent by construction.
//   * The sorted list is written as one triangle list into the single
//     dynamic VB, then every non-empty bucket is ONE DrawPrimitive with its
//     StateProfile applied through the existing state contract.
//   * Every state write happens between SpriteFlushShield_Capture() and
//     Close(), so the rw cache / RW driver cache / raw device / stage states /
//     geometry are restored on every exit path, including a fault.
//
// The camera math mirrors forwardplus.cpp FpGetSceneCameraMatrices (frame LTM
// + view window), but projects on the CPU because the batch is an Im2D-style
// XYZRHW draw: pre-transformed vertices touch no world/view/projection state,
// so none has to be saved or restored.

struct FxSpriteVertex
{
	float	x, y, z, rhw;
	DWORD	color;
	float	u, v;
};

#define FXSPRITE_FVF	(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)

struct FxCam
{
	RwV3d	right, up, at, pos;	// camera frame LTM axes
	float	nearZ, farZ;
	float	scaleX, scaleY;		// NDC per view unit at depth 1
	float	halfW, halfH;		// viewport pixels / 2
	bool	ortho;
};

// Per-frame scratch: all POD, all bounded by the pool (no heap).
static unsigned short sOrder[GPUPART_MAX_POOL];		// bucket-sorted instance ids
static unsigned short sTmp[GPUPART_MAX_POOL];		// counting-sort output
static unsigned char sDepthKey[GPUPART_MAX_POOL];	// 0 = far .. 255 = near
static unsigned char sBucketOf[GPUPART_MAX_POOL];	// 0xFF = culled
static int sBucketStart[GPUPART_BUCKETS + 1];
static int sBucketCursor[GPUPART_BUCKETS];
static int sBucketQuads[GPUPART_BUCKETS];
static int sBucketVtx[GPUPART_BUCKETS];		// first vertex of the bucket in the VB
static unsigned short sDepthCount[GPUPART_DEPTH_BUCKETS];

// Fixed draw order: opaque first, then additive, then translucent, then
// multiply (revc-09-merge.md section 6.2). Buckets iterate this order.
static const unsigned char kBlendDrawOrder[GPUFX_BLEND_COUNT] = {
	GPUFX_BLEND_OPAQUE, GPUFX_BLEND_CUTOUT, GPUFX_BLEND_ADDITIVE,
	GPUFX_BLEND_ALPHA_ADD, GPUFX_BLEND_ALPHA, GPUFX_BLEND_MULTIPLY
};

static StateProfile
BucketProfile(int group)
{
	switch(group){
	case GPUFX_BLEND_OPAQUE:		return SP_Opaque;
	case GPUFX_BLEND_CUTOUT:		return SP_Cutout;
	case GPUFX_BLEND_ADDITIVE:	return SP_AdditiveGlow;
	// No SP_TranslucentAdd exists in this tree yet: the alpha-additive
	// bucket falls back to the normal-alpha profile (still sorted) until
	// the profile is added to statecontract.
	case GPUFX_BLEND_ALPHA_ADD:	return SP_Faded;
	case GPUFX_BLEND_ALPHA:		return SP_Faded;
	case GPUFX_BLEND_MULTIPLY:	return SP_Multiply;
	}
	return SP_Faded;
}

static bool
BucketNeedsSort(int bucket)
{
	int g = bucket / GPUPART_TEX_PAGES;
	return g == GPUFX_BLEND_ALPHA || g == GPUFX_BLEND_ALPHA_ADD;
}

static int
BucketKey(const GpuParticleInst *p)
{
	int g = p->blendGroup;
	if(g < 0 || g >= GPUFX_BLEND_COUNT)
		g = GPUFX_BLEND_ALPHA;
	int t = p->texPage;
	if(t < 0 || t >= GPUPART_TEX_PAGES)
		t = 0;
	return g * GPUPART_TEX_PAGES + t;
}

static bool
FxCamBuild(FxCam *c, RwCamera *cam)
{
	RwFrame *frame = RwCameraGetFrame(cam);
	if(!frame)
		return false;
	// The game poses the camera frame earlier in the frame; the cached LTM is
	// only refreshed by RwFrameUpdateObjects (idempotent here).
	RwFrameUpdateObjects(frame);
	const RwMatrix *ltm = RwFrameGetLTM(frame);
	if(!ltm)
		return false;
	c->right = ltm->right;
	c->up = ltm->up;
	c->at = ltm->at;
	c->pos = ltm->pos;
	if(!VecFinite(c->right) || !VecFinite(c->up) ||
	   !VecFinite(c->at) || !VecFinite(c->pos))
		return false;

	RwRaster *ras = RwCameraGetRaster(cam);
	if(!ras || ras->width <= 0 || ras->height <= 0)
		return false;
	c->halfW = (float)ras->width * 0.5f;
	c->halfH = (float)ras->height * 0.5f;

	const RwV2d &vw = cam->viewWindow;
	// NaN-safe form: `!(x > eps)` rejects NaN as well as <= eps.
	if(!(vw.x > 1e-7f) || !(vw.y > 1e-7f))
		return false;
	c->nearZ = (cam->nearPlane > 1e-7f) ? cam->nearPlane : 0.5f;
	c->farZ = (cam->farPlane > c->nearZ * 1.001f) ? cam->farPlane : c->nearZ * 1000.0f;
	c->ortho = cam->projectionType == rwPARALLEL;
	if(c->ortho){
		c->scaleX = 1.0f / vw.x;
		c->scaleY = 1.0f / vw.y;
	}else{
		c->scaleX = c->nearZ / vw.x;
		c->scaleY = c->nearZ / vw.y;
	}
	return FiniteF(c->nearZ) && FiniteF(c->farZ) &&
	       FiniteF(c->scaleX) && FiniteF(c->scaleY) &&
	       FiniteF(c->halfW) && FiniteF(c->halfH);
}

// SEH-fenced camera acquisition: the camera/frame/raster pointers come from
// game globals; a stale or torn-down camera must fail the draw closed, never
// propagate into the render hook. POD-only (C2712-safe).
static bool
FxCamBuildSafe(FxCam *c, RwCamera *cam)
{
	if(!c || !cam)
		return false;
	__try{
		return FxCamBuild(c, cam);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("gpu_part_cam_fault"))
			dbglog("[gpu_part] camera acquisition FAULT code=0x%08X",
			       GetExceptionCode());
		return false;
	}
}

// World -> screen-space XYZRHW quad centre. False when behind the camera
// (perspective) or fully off-screen. depth = 0 near .. 1 far for the sort key;
// zd = D3D depth for the vertex; rhw = 1/w.
static bool
FxProject(const FxCam *c, const GpuParticleInst *p, float *sx, float *sy,
          float *depth, float *zd, float *rhw, float *halfW, float *halfH)
{
	// Finite guard on the pooled instance before any camera math.
	if(!FiniteF(p->posx) || !FiniteF(p->posy) || !FiniteF(p->posz) ||
	   !FiniteF(p->size))
		return false;
	float rx = p->posx - c->pos.x;
	float ry = p->posy - c->pos.y;
	float rz = p->posz - c->pos.z;
	float vx = rx * c->right.x + ry * c->right.y + rz * c->right.z;
	float vy = rx * c->up.x + ry * c->up.y + rz * c->up.z;
	float vz = rx * c->at.x + ry * c->at.y + rz * c->at.z;

	float span = c->farZ - c->nearZ;
	if(span < 1e-6f)
		span = 1e-6f;
	float d = (vz - c->nearZ) / span;
	if(d < 0.0f)
		d = 0.0f;
	if(d > 1.0f)
		d = 1.0f;

	float px, py, hw, hh, w, z;
	if(c->ortho){
		w = 1.0f;
		px = vx * c->scaleX;
		py = vy * c->scaleY;
		hw = p->size * 0.5f * c->halfW * c->scaleX;
		hh = p->size * 0.5f * c->halfH * c->scaleY;
		z = d;
	}else{
		if(vz <= c->nearZ)
			return false;
		float inv = 1.0f / vz;
		w = vz;
		px = vx * c->scaleX * inv;
		py = vy * c->scaleY * inv;
		hw = p->size * 0.5f * c->halfW * c->scaleX * inv;
		hh = p->size * 0.5f * c->halfH * c->scaleY * inv;
		// D3D perspective depth: z = f/(f-n) + n*f/((n-f)*w).
		z = c->farZ / span + (c->nearZ * c->farZ / (c->nearZ - c->farZ)) * inv;
	}
	if(z < 0.0f)
		z = 0.0f;
	if(z > 1.0f)
		z = 1.0f;
	// Fill-rate guard: a near sprite must not cover the screen.
	if(hw > GPUPART_MAX_HALF_PX)
		hw = GPUPART_MAX_HALF_PX;
	if(hh > GPUPART_MAX_HALF_PX)
		hh = GPUPART_MAX_HALF_PX;
	if(hw < 0.5f)
		hw = 0.5f;
	if(hh < 0.5f)
		hh = 0.5f;

	float x = (px * 0.5f + 0.5f) * (c->halfW * 2.0f);
	float y = (0.5f - py * 0.5f) * (c->halfH * 2.0f);
	if(x + hw < 0.0f || x - hw > c->halfW * 2.0f)
		return false;
	if(y + hh < 0.0f || y - hh > c->halfH * 2.0f)
		return false;

	float invW = 1.0f / w;
	// Reject any non-finite output (camera matrix/degenerate vz) before it
	// reaches the VB or the depth sort key.
	if(!FiniteF(x) || !FiniteF(y) || !FiniteF(d) ||
	   !FiniteF(z) || !FiniteF(invW) || !FiniteF(hw) || !FiniteF(hh))
		return false;

	*sx = x;
	*sy = y;
	*depth = d;
	*zd = z;
	*rhw = invW;
	*halfW = hw;
	*halfH = hh;
	return true;
}

// Classify every live instance into its bucket and order each bucket by
// emission. Returns the number of drawable quads.
static int
BuildSorted(const FxCam &c)
{
	memset(sBucketQuads, 0, sizeof(sBucketQuads));
	int cap = gGpuPart.poolCapacity;
	if(cap > GPUPART_MAX_POOL)
		cap = GPUPART_MAX_POOL;
	int total = 0;
	for(int i = 0; i < cap; i++){
		GpuParticleInst *p = &gPool[i];
		sBucketOf[i] = 0xFF;
		if(!p->alive)
			continue;
		float sx, sy, depth, zd, rhw, hw, hh;
		if(!FxProject(&c, p, &sx, &sy, &depth, &zd, &rhw, &hw, &hh))
			continue;
		int b = BucketKey(p);
		sBucketOf[i] = (unsigned char)b;
		// Ascending key = far to near for the counting sort.
		int k = (int)(255.0f - depth * 255.0f + 0.5f);
		if(k < 0)
			k = 0;
		if(k > 255)
			k = 255;
		sDepthKey[i] = (unsigned char)k;
		sBucketQuads[b]++;
		total++;
	}

	int sum = 0;
	for(int b = 0; b < GPUPART_BUCKETS; b++){
		sBucketStart[b] = sum;
		sBucketCursor[b] = sum;
		sum += sBucketQuads[b];
	}
	sBucketStart[GPUPART_BUCKETS] = sum;

	for(int i = 0; i < cap; i++){
		int b = sBucketOf[i];
		if(b == 0xFF)
			continue;
		sOrder[sBucketCursor[b]++] = (unsigned short)i;
	}

	// Stable counting sort, translucent groups only (far to near).
	for(int b = 0; b < GPUPART_BUCKETS; b++){
		int n = sBucketQuads[b];
		if(n <= 1 || !BucketNeedsSort(b))
			continue;
		int start = sBucketStart[b];
		memset(sDepthCount, 0, sizeof(sDepthCount));
		for(int k = 0; k < n; k++)
			sDepthCount[sDepthKey[sOrder[start + k]]]++;
		int acc = 0;
		for(int k = 0; k < GPUPART_DEPTH_BUCKETS; k++){
			int cnt = sDepthCount[k];
			sDepthCount[k] = (unsigned short)acc;
			acc += cnt;
		}
		for(int k = 0; k < n; k++){
			int idx = sOrder[start + k];
			sTmp[sDepthCount[sDepthKey[idx]]++] = (unsigned short)idx;
		}
		for(int k = 0; k < n; k++)
			sOrder[start + k] = sTmp[k];
	}
	return total;
}

// Lazily (re)create the single vertex buffer. Managed pool: the RW/D3D
// runtime re-creates it on device reset, so this module needs no reset hook
// of its own. D3D9 rejects D3DUSAGE_DYNAMIC with D3DPOOL_MANAGED (and
// D3DLOCK_DISCARD on a non-dynamic buffer), so the managed VB uses
// WRITEONLY and plain Lock(0). Grows up to the pool ceiling, never shrinks.
static bool
EnsureVB(IDirect3DDevice9 *dev, int quads)
{
	if(!dev)
		return false;
	if(quads > GPUPART_MAX_POOL)
		quads = GPUPART_MAX_POOL;
	if(quads <= 0)
		return false;
	// Device replaced by a fresh object (not a D3D reset, which keeps the
	// managed VB): the old buffer belongs to the previous device - drop it.
	if(s_spriteVB && s_spriteVBDev != dev){
		IDirect3DVertexBuffer9 *old = s_spriteVB;
		s_spriteVB = NULL;
		s_spriteVBQuads = 0;
		s_spriteVBDev = NULL;
		ReleaseVBSafe(old);
	}
	if(s_spriteVB && s_spriteVBQuads >= quads)
		return true;
	// Drop the previous buffer first: sever the handle, then Release through
	// the fault fence so a torn-down device cannot leave a stale pointer.
	if(s_spriteVB){
		IDirect3DVertexBuffer9 *old = s_spriteVB;
		s_spriteVB = NULL;
		s_spriteVBQuads = 0;
		s_spriteVBDev = NULL;
		ReleaseVBSafe(old);
	}
	IDirect3DVertexBuffer9 *created = NULL;
	HRESULT hr = E_FAIL;
	__try{
		hr = dev->CreateVertexBuffer(quads * GPUPART_VERTS_PER_QUAD * sizeof(FxSpriteVertex),
		                             D3DUSAGE_WRITEONLY,
		                             FXSPRITE_FVF, D3DPOOL_MANAGED, &created, NULL);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		hr = E_FAIL;
	}
	if(FAILED(hr) || !created){
		// Release any partially-created handle (never leak on a failed create).
		if(created)
			ReleaseVBSafe(created);
		s_spriteVB = NULL;
		s_spriteVBQuads = 0;
		s_spriteVBDev = NULL;
		return false;
	}
	s_spriteVB = created;
	s_spriteVBQuads = quads;
	s_spriteVBDev = dev;
	return true;
}

// One screen-space quad, two triangles, premultiplied for the additive group.
static void
WriteQuad(const FxCam &c, const GpuParticleInst *p, FxSpriteVertex *q)
{
	float sx, sy, depth, zd, rhw, hw, hh;
	if(!FxProject(&c, p, &sx, &sy, &depth, &zd, &rhw, &hw, &hh)){
		memset(q, 0, sizeof(FxSpriteVertex) * GPUPART_VERTS_PER_QUAD);
		return;
	}

	float life = (p->life > 1e-6f) ? p->life : 1e-6f;
	float t = p->age / life;
	if(t < 0.0f)
		t = 0.0f;
	if(t > 1.0f)
		t = 1.0f;
	float a = (float)((p->tint >> 24) & 0xFF) * (1.0f / 255.0f) * (1.0f - t);
	int ia = (int)(a * 255.0f + 0.5f);
	if(ia < 0)
		ia = 0;
	if(ia > 255)
		ia = 255;
	int r = (int)((p->tint >> 16) & 0xFF);
	int g = (int)((p->tint >> 8) & 0xFF);
	int b = (int)(p->tint & 0xFF);
	// ONE/ONE additive must be opacity-premultiplied (RAGE/CE rule); the
	// SRCALPHA groups are multiplied by the blender already.
	if(p->blendGroup == GPUFX_BLEND_ADDITIVE){
		r = r * ia / 255;
		g = g * ia / 255;
		b = b * ia / 255;
	}
	DWORD col = D3DCOLOR_ARGB(ia, r, g, b);

	float x0 = sx - hw, x1 = sx + hw;
	float y0 = sy - hh, y1 = sy + hh;

	// TL, TR, BR, TL, BR, BL (clockwise on a y-down screen).
	q[0].x = x0; q[0].y = y0; q[0].u = 0.0f; q[0].v = 0.0f;
	q[1].x = x1; q[1].y = y0; q[1].u = 1.0f; q[1].v = 0.0f;
	q[2].x = x1; q[2].y = y1; q[2].u = 1.0f; q[2].v = 1.0f;
	q[3].x = x0; q[3].y = y0; q[3].u = 0.0f; q[3].v = 0.0f;
	q[4].x = x1; q[4].y = y1; q[4].u = 1.0f; q[4].v = 1.0f;
	q[5].x = x0; q[5].y = y1; q[5].u = 0.0f; q[5].v = 1.0f;
	for(int k = 0; k < GPUPART_VERTS_PER_QUAD; k++){
		q[k].z = zd;
		q[k].rhw = rhw;
		q[k].color = col;
	}
}

// Lock the VB with a fault fence. Returns false (and leaves *data NULL) on
// failure or fault; the caller must only Unlock after a true return.
static bool
LockVBSafe(IDirect3DVertexBuffer9 *vb, void **data)
{
	if(!vb || !data)
		return false;
	*data = NULL;
	__try{
		if(FAILED(vb->Lock(0, 0, data, 0)))
			return false;
		if(!*data){
			// Lock succeeded but handed back no pointer: balance it.
			vb->Unlock();
			return false;
		}
		return true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		*data = NULL;
		return false;
	}
}

// Unlock with a fault fence (called from FillVB's __finally - C2702 forbids a
// lexical __except there).
static void
UnlockVBSafe(IDirect3DVertexBuffer9 *vb)
{
	if(!vb)
		return;
	__try{
		vb->Unlock();
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("gpu_part_vbunlock_fault"))
			dbglog("[gpu_part] vertex buffer Unlock FAULT code=0x%08X",
			       GetExceptionCode());
	}
}

// Fill the VB in bucket order. Returns the number of quads written.
static int
FillVB(const FxCam &c, IDirect3DDevice9 *dev)
{
	int total = 0;
	for(int b = 0; b < GPUPART_BUCKETS; b++)
		total += sBucketQuads[b];
	if(total <= 0 || total > GPUPART_MAX_POOL)
		return 0;
	if(!EnsureVB(dev, total))
		return 0;
	IDirect3DVertexBuffer9 *vb = s_spriteVB;
	if(!vb)
		return 0;
	FxSpriteVertex *v = NULL;
	if(!LockVBSafe(vb, (void**)&v) || !v)
		return 0;
	int written = 0;
	// SEH fence: a fault in the quad math/write must still unlock the VB.
	// The __finally only calls the fenced helper (C2702).
	__try{
		for(int b = 0; b < GPUPART_BUCKETS; b++){
			// DrawPrimitive takes a vertex index, not a quad index.
			sBucketVtx[b] = written * GPUPART_VERTS_PER_QUAD;
			int n = sBucketQuads[b];
			for(int k = 0; k < n; k++){
				GpuParticleInst *p = &gPool[sOrder[sBucketStart[b] + k]];
				WriteQuad(c, p, v + (size_t)(written + k) * GPUPART_VERTS_PER_QUAD);
			}
			written += n;
		}
	}__finally{
		UnlockVBSafe(vb);
	}
	return written;
}

static void
SetStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value)
{
	RwD3D9SetTextureStageState(stage, (RwUInt32)type, value);
	IDirect3DDevice9 *dev = d3d9device;
	if(dev)
		dev->SetTextureStageState(stage, type, value);
}

// Saved FFP/device state acquired before the shield Capture. POD only.
struct FxSavedPipe
{
	IDirect3DVertexShader9 *vs;
	IDirect3DPixelShader9 *ps;
	DWORD ttf;
	DWORD tci;
	BOOL haveVS, havePS, haveTTF, haveTCI;
};

// SEH-fenced state acquisition (shader pair + stage-0 transform state). A
// fault leaves any already-AddRef'd pointers in *s for the caller's release
// helper; nothing has been written to the device yet. POD-only (C2712-safe).
static bool
FxSavedPipeAcquire(IDirect3DDevice9 *dev, FxSavedPipe *s)
{
	if(!dev || !s)
		return false;
	s->vs = NULL;
	s->ps = NULL;
	s->ttf = 0;
	s->tci = 0;
	s->haveVS = s->havePS = s->haveTTF = s->haveTCI = FALSE;
	__try{
		s->haveVS = SUCCEEDED(dev->GetVertexShader(&s->vs)) && s->vs != NULL;
		s->havePS = SUCCEEDED(dev->GetPixelShader(&s->ps)) && s->ps != NULL;
		s->haveTTF = SUCCEEDED(dev->GetTextureStageState(
			0, D3DTSS_TEXTURETRANSFORMFLAGS, &s->ttf));
		s->haveTCI = SUCCEEDED(dev->GetTextureStageState(
			0, D3DTSS_TEXCOORDINDEX, &s->tci));
		return true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("gpu_part_pipeacq_fault"))
			dbglog("[gpu_part] state acquisition FAULT code=0x%08X",
			       GetExceptionCode());
		return false;
	}
}

// SEH-fenced restore, called from RenderBatches' __finally (C2702: no
// __except lexically inside a __finally). Only fields whose read succeeded
// are replayed; a fault is swallowed so Close() and the ref release still run.
static void
FxSavedPipeRestoreSafe(const FxSavedPipe *s)
{
	if(!s)
		return;
	__try{
		if(s->haveTTF)
			SetStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, s->ttf);
		if(s->haveTCI)
			SetStageState(0, D3DTSS_TEXCOORDINDEX, s->tci);
		if(s->haveVS)
			RwD3D9SetVertexShader(s->vs);
		if(s->havePS)
			RwD3D9SetPixelShader(s->ps);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("gpu_part_pipeclear_fault"))
			dbglog("[gpu_part] state restore FAULT code=0x%08X",
			       GetExceptionCode());
	}
}

// SEH-fenced COM ref release: each Release has its own fence so a fault on one
// object cannot skip the other, and the handles are severed first so a faulted
// Release can never be double-released by a later path.
static void
FxSavedPipeReleaseSafe(FxSavedPipe *s)
{
	if(!s)
		return;
	IDirect3DVertexShader9 *vs = s->vs;
	IDirect3DPixelShader9 *ps = s->ps;
	s->vs = NULL;
	s->ps = NULL;
	s->haveVS = s->havePS = FALSE;
	__try{
		if(vs)
			vs->Release();
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("gpu_part_vsrel_fault"))
			dbglog("[gpu_part] vertex shader Release FAULT code=0x%08X",
			       GetExceptionCode());
	}
	__try{
		if(ps)
			ps->Release();
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("gpu_part_psrel_fault"))
			dbglog("[gpu_part] pixel shader Release FAULT code=0x%08X",
			       GetExceptionCode());
	}
}

// State-bracketed draw of every non-empty bucket. One SEH fence covers state
// acquisition, the shield Capture, the draw and the cleanup: the shader pair
// (not covered by the shield) and the stage-0 transform state are restored and
// released in __finally on every path, including a fault in acquisition or in
// Capture itself (Capture arms its window depth before its reads, so Close
// pairs the level). The __finally calls only SEH-contained helpers (C2702).
static void
RenderBatches(IDirect3DDevice9 *dev)
{
	if(!dev || !s_spriteVB)
		return;
	FxSavedPipe saved;
	saved.vs = NULL;
	saved.ps = NULL;
	saved.ttf = 0;
	saved.tci = 0;
	saved.haveVS = saved.havePS = saved.haveTTF = saved.haveTCI = FALSE;
	bool shieldCaptured = false;
	__try{
		if(!FxSavedPipeAcquire(dev, &saved))
			return;
		// Capture BEFORE any state write. A Capture fault still reaches the
		// __finally, which calls Close and releases the saved shader refs.
		shieldCaptured = true;
		SpriteFlushShield_Capture();
		// Go through RW's wrappers so its driver shader cache stays coherent
		// with the NULL binding; the previous pair is restored in finally.
		RwD3D9SetVertexShader(NULL);
		RwD3D9SetPixelShader(NULL);
		RwD3D9SetFVF(FXSPRITE_FVF);
		RwD3D9SetStreamSource(0, s_spriteVB, 0, sizeof(FxSpriteVertex));

		SetStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		SetStageState(0, D3DTSS_TEXCOORDINDEX, 0);
		if(gpWhiteTexture && gpWhiteTexture->raster){
			// Existing sprite path's neutral texture; the M4 harvest
			// replaces this binding, not the batch.
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, gpWhiteTexture->raster);
			RwD3D9SetTexture(gpWhiteTexture, 0);
			SetStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
			SetStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
			SetStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
			SetStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
			SetStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
			SetStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
		}else{
			SetStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
			SetStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
			SetStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
			SetStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
		}
		SetStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		SetStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

		int lastProf = -1;
		int calls = 0;
		int buckets = 0;
		for(int oi = 0; oi < GPUFX_BLEND_COUNT; oi++){
			int grp = kBlendDrawOrder[oi];
			for(int page = 0; page < GPUPART_TEX_PAGES; page++){
				int b = grp * GPUPART_TEX_PAGES + page;
				int n = sBucketQuads[b];
				if(n <= 0)
					continue;
				if(grp != lastProf){
					StateProfile prof = BucketProfile(grp);
					stateProfileApply(prof, "gpu_part");
					ZState_ForceZWrite((BOOL)stateProfileValue(prof, SC_ZWrite),
					                   "gpu_part");
					lastProf = grp;
				}
				RwD3D9DrawPrimitive(D3DPT_TRIANGLELIST, sBucketVtx[b], n * 2);
				calls++;
				buckets++;
			}
		}
		gGpuPart.drawCalls = (DWORD)calls;
		gGpuPart.bucketsUsed = (DWORD)buckets;
	}__finally{
		// Helpers only: each is SEH-contained, so one faulted restore cannot
		// skip the shader release or the shield Close.
		FxSavedPipeRestoreSafe(&saved);
		FxSavedPipeReleaseSafe(&saved);
		if(shieldCaptured)
			SpriteFlushShield_Close();
	}
}

void
GPUParticles_Render(const char *tag)
{
	(void)tag;
	if(!Active())
		return;
	if(gGpuPart.poolCount <= 0)
		return;

	IDirect3DDevice9 *dev = d3d9device;
	RwCamera *cam = Scene.camera;
	FxCam c;
	if(!dev || !cam || !FxCamBuildSafe(&c, cam)){
		gGpuPart.drawSkipped++;
		return;
	}

	if(BuildSorted(c) <= 0){
		gGpuPart.drawSkipped++;
		return;
	}

	int written = FillVB(c, dev);
	if(written <= 0){
		gGpuPart.drawSkipped++;
		return;
	}

	gGpuPart.quadsDrawn = (DWORD)written;
	gGpuPart.lastDrawTick = GameTimeMs();
	RenderBatches(dev);
}
