// ============================================================
// mirrorPass.cpp - W7: CMirrors composite distortion fix (phase 2)
//
// Backport of the expIV mirrorPass module
// (E:/dev(dave)/skygfx_plus_expIV/src/render/mirrorPass.cpp/.h,
// 799 L). Phase 1 landed the module STRUCTURE:
//   - the composite save/restore state block (MirrorCompositeSaved,
//     MirrorRestoreState3L, MirrorPass_CompositeRestore),
//   - the composite entry itself (MirrorPass_Composite, lineage
//     :297),
//   - the shader-latch reset and an idempotent init stub.
// Phase 2 (this revision) adds:
//   - the CMirrors::RenderMirrorBuffer hook (0x53EABA) and its
//     install in mirrorPass_init(),
//   - the band fix (MirrorPass_ForceFFP / MirrorPass_LeaveFFP),
//   - the depth span guard (MirrorPass_DepthScopeBegin/End) and the
//     cull span guard (pipeEnterCullMode/pipeExitCullMode),
//   - the gate chain (lineage :676) and the trailing-quad guard,
//     which detects the actual Im3D quad from the span's TempBuffer
//     writes (the game's 50 m sphere test is kept only as a fallback).
//
// The fix: SA's composite is CMirrors::RenderMirrorBuffer
// (0x726090), whose single call site is inside CMain::Render at
// 0x53EABA. The hook ALWAYS runs the game's function first, then -
// when the fix is on and the game took its plain fullscreen
// mirror-blit branch - OVERDRAWS the same fullscreen quad through
// Mirror_Composite.ps: a per-pixel projective fetch of
// CMirrors::pBuffer (s0) from the fragment's own NDC - the
// FusionFix mirrorPS1.asm port ("fixed distorted mirror reflections
// thanks to nukie"). Every other case (fix off, no mirror, 8-track
// Im3D screens, stadium quad, shader missing, fault) falls through
// to the game's own output untouched.
//
// WHY PROJECTIVE: the vanilla Im2D blit hands the rasterizer fixed
// UVs {1,0}{1,1}{0,1}{0,0} over the screen quad; with RW's constant
// recipCameraZ that interpolation is linear and lands on the same
// texels the per-pixel path computes for a screen-aligned quad - the
// composite is therefore no-regress on the vanilla path, while the
// UV DERIVES from the fragment position exactly like mirrorPS1.asm
// (rcp |w|, mad). The mapping stays correct by construction for any
// future 3D/Im3D mirror quad (varying clip w) with zero shader
// change, and gives the IV-style colour-scale/alpha operands (c0.y/z)
// a live home for follow-up corrections.
//
// STATE DOCTRINE: the pass writes only rw-cache render states - the
// SAME state set CMirrors::RenderMirrorBuffer itself writes - and
// restores that exact post-function baseline in __finally. Raw D3D9
// geom states are snapshotted (SaveRawGeomStates/RestoreRawGeomStates)
// and the PS constant registers c0/c1 are restored around the draw from a
// snapshot-once shadow (s_psConstShadow; the slow GetPixelShaderConstantF
// runs once per device lifetime, not per frame, and the snapshot is keyed
// on the device so a Reset heals it without a caller). overrideIm2dPixelShader
// is reset in __finally. A swallowed renderer fault is latched in a POD
// flag and reported to the caller (MirrorPass_Composite returns false),
// so a faulted overdraw can never be mistaken for a drawn one. C2712:
// every local in the SEH spans is POD.
//
// SM3.0 / division safety: Mirror_Composite.hlsl guards its rcp with
// 1e-7; the CPU side floors the near-clip recip the same way.
// ============================================================

#include "skygfx.h"
#include "mirrorPass.h"
#include "mirror_internal.h"

// ---- lineage dependencies dropped from this port ----------------
// transparency.h (Transparency_SetZEnabled) and profiler.h
// (PF_SCOPE/PfBindPS/PfDraw) are not part of this port's contract:
//   - Transparency_SetZEnabled(false) is replaced by
//     pipeDeviceStateSet(D3DRS_ZENABLE, D3DZB_FALSE) - the same Z-test
//     OFF write, but through the L1/L2/L3 choke point (see the
//     pipelinecommon.cpp doctrine) instead of a single-layer set;
//   - the profiler instrumentation is omitted (diagnostics.h is not in
//     this TU's include set; the phase-1 surface already dropped it).
// The lineage's pipeCullScopeBegin/End maps onto THIS tree's
// pipeEnterCullMode/pipeExitCullMode (skygfx.h:1352-1370), and
// dbglog_once maps onto dbglog_first (skygfx.h:143).

// ---- game globals (gta-reversed Mirrors.cpp addresses) ----------------
// CMirrors::pBuffer 0xC7C71C - the mirror render target (1024x512 or
// 512x256 per fx quality, Mirrors.cpp CreateBuffer).
RwRaster *&CMirrors__pBuffer = *(RwRaster**)0xC7C71C;
// CMirrors::pZBuffer 0xC7C720 - the mirror depth target (same dimensions;
// CMirrors::BeforeMainRender renders through it). NULL = unusable mirror.
RwRaster *&CMirrors__pZBuffer = *(RwRaster**)0xC7C720;
// CMirrors::bRenderingReflection 0xC7C728 - true only while the reflected
// world renders into pBuffer (BeforeMainRender), false afterwards.
bool &CMirrors__bRenderingReflection = *(bool*)0xC7C728;
// CMirrors::d3dRestored 0xC7C729 - set on a device restore; the
// D3DPOOL_DEFAULT mirror surfaces are stale until CMirrors::
// BeforeConstructRenderList re-creates them.
bool &CMirrors__d3dRestored = *(bool*)0xC7C729;
// CMirrors::MirrorFlags 0xC7C618 - eZoneAttributes bitfield
// (STAIRS = 0x2, CullZones.h). Read by the hook's 8-track gate only.
uint8 &CMirrors__MirrorFlags = *(uint8*)0xC7C618;

// TypeOfMirror / bFudgeNow already have globals in envmap.cpp:733-734 -
// consume those, do NOT redefine (duplicate symbol).
extern int  &CMirrors__TypeOfMirror;	// envmap.cpp - 0xC7C724
extern bool &bFudgeNow;			// envmap.cpp - 0xC7C72A

#define MIRROR_TYPE_NONE	0
#define MIRROR_FLAG_STAIRS	0x2	// eZoneAttributes::STAIRS

// Trailing world-space quad guard - FALLBACK ONLY (detection: see the
// MirrorIm3DSnap block below). This is the game's own proximity test
// (Mirrors.cpp:196): within 50 m of this point RenderMirrorBuffer MAY draw
// an Im3D quad with the mirror texture after the blit - the fullscreen
// overdraw (Z-test off) would bury it. It runs only when TempBuffer
// detection reports "unchanged", which cannot PROVE the quad did not draw.
// NOTE: the point is the quad centre with X and Z swapped (the quad spans
// x=216, y=[-45,-39], z=[1000,1006]) - exe-verified, not a decompiler
// artifact: 0x8729EC/F0/F4 = 1003/-42/216 and 0x858B40 = 50.0f are the
// constants the exe's own distance test at 0x726447 reads. That mismatch
// is a property of the game's test, reproduced verbatim here, not of this
// guard.
// Plain floats: file-scope constants, no dynamic initialisation.
static const float kMirrorStadiumQuadX = 1003.0f;
static const float kMirrorStadiumQuadY = -42.0f;
static const float kMirrorStadiumQuadZ = 216.0f;
static const float kMirrorStadiumQuadRadiusSq = 50.0f * 50.0f;

// ============================================================
// Trailing Im3D quad DETECTION (replaces the stadium-proximity hack as the
// primary signal).
//
// Mirrors.cpp (gta-reversed RenderMirrorBuffer tail) draws a world-space
// Im3D quad with the mirror texture AFTER the blit, on BOTH branches, when
// the camera passes the game's 50 m test. On the plain-blit branch Z-test
// and Z-write are OFF for that draw, so it is a pure overlay: the
// composite's opaque fullscreen overdraw after RenderMirrorBuffer returns
// would bury it. The sphere test is only a PROXY for the draw - and a
// shifted one (see kMirrorStadiumQuad* above) - so it stands down where
// nothing is drawn and can miss the real quad.
//
// Detection instead of prediction: SA batches every Im3D draw through the
// shared TempBuffer - vertices at 0xC4D958 (RwIm3DVertex, 36-byte stride;
// the same buffer this tree's waterPipe/particles_gpu consume as
// TempVertexBuffer, main.cpp:89) and the pending-batch counters at
// 0xC4B950/0xC4B954. On the plain-blit branch the trailing quad is the ONLY
// Im3D writer inside the span: the blit is the shared Im2D primitive
// 0x734EA0 fed a static RwIm2DVertex array at 0xC7C5A8 with indices at
// 0x8D5E38 (exe-verified: the blit branch 0x726143-0x72628C writes only
// 0xC7C5xx), so it never touches the Im3D TempBuffer. A TempBuffer change
// across the span therefore PROVES the quad drew:
//   - counters differ  -> the quad set verts=4 / idx=6, or
//   - the first quad's 144 bytes differ -> the 4 verts were overwritten
//                         (pre-span count was 0, so they land at [0..3]).
// Exe-verified quad writes: vertices 0xC4D958..0xC4D9E3 (4 x 36 B, positions
// 216/-45/1000 .. 216/-39/1006), counters set to verts=4 / idx=6 at
// 0x72660A-0x726614 right before the 0x7EF450/0x7EF550/0x7EF520 triplet.
// The 8-track branch also writes the buffer but is gated out before this
// check is consumed, so it can never reach it.
//
// WHY NOT HOOK RwIm3DTransform (0x7EF450): that is a hot global function
// used by every effect/sprite batch in the game; a module hook there would
// add a branch to the whole renderer for one mirror-only question, while
// the TempBuffer snapshot answers the same question with zero global hooks.
// WHY THE FALLBACK: identical content cannot PROVE the quad did not draw (a
// pathological identical camera-space transform), so the game's sphere test
// is kept for that case. Direction matters: detection can only make the
// guard stand down EARLIER - it never overdraws where a draw was proven.
// ============================================================
static RwIm3DVertex *const kMirrorIm3DTempVerts = (RwIm3DVertex*)0xC4D958;
static DWORD &kMirrorIm3DTempVertsStored = *(DWORD*)0xC4B950;
static DWORD &kMirrorIm3DTempIndicesStored = *(DWORD*)0xC4B954;

struct MirrorIm3DSnap {
	DWORD vertsStored;
	DWORD indicesStored;
	RwIm3DVertex firstQuad[4];	// the trailing quad's vertex footprint
};

static void
MirrorIm3DSnapCapture(MirrorIm3DSnap *s)
{
	s->vertsStored = kMirrorIm3DTempVertsStored;
	s->indicesStored = kMirrorIm3DTempIndicesStored;
	for(int i = 0; i < 4; i++)
		s->firstQuad[i] = kMirrorIm3DTempVerts[i];
}

static bool
MirrorIm3DBytesDiffer(const void *a, const void *b, unsigned n)
{
	const unsigned char *pa = (const unsigned char*)a;
	const unsigned char *pb = (const unsigned char*)b;
	for(unsigned i = 0; i < n; i++)
		if(pa[i] != pb[i]) return true;
	return false;
}

static bool
MirrorIm3DSnapChanged(const MirrorIm3DSnap *a, const MirrorIm3DSnap *b)
{
	if(a->vertsStored != b->vertsStored || a->indicesStored != b->indicesStored)
		return true;
	return MirrorIm3DBytesDiffer(a->firstQuad, b->firstQuad, sizeof a->firstQuad);
}


// overrideIm2dPixelShader is defined in postfx.cpp:776. The lineage
// included postfx.h for it; this tree's postfx.h does not declare it,
// so extern it here (same idiom as main.cpp:1893).
extern void *overrideIm2dPixelShader;

// Not carried by a header in this tree (same local-declaration idiom
// as postfx.cpp:3640 / pipelinecommon.cpp:1827).
void makePS(int res, void **sh);
void _rwD3D9RenderStateFlushCache(void);
// Fault path of the hook's orig-call __finally (mirror_spans.cpp). Not
// carried in mirror_internal.h - local-declaration idiom.
void MirrorPass_FaultExit(IDirect3DVertexShader9 *staleVS,
                          IDirect3DPixelShader9 *stalePS,
                          IDirect3DBaseTexture9 *staleS0,
                          const MirrorDepthSnap *depthSnap, bool depthSnapValid,
                          RwUInt32 savedCull);

// skygfx.h includes resource.h, so the canonical define is live once the
// wiring lands IDR_MIRROR_COMPOSITE there. Keep the numeric fallback so
// the TU still compiles while the resource is missing (postfx_underwater
// idiom); makePS then logs the failure and the composite bails to the
// vanilla blit. 277 is the ID reserved by the W7 lineage (276 = W7-D).
#ifndef IDR_MIRROR_COMPOSITE
#define IDR_MIRROR_COMPOSITE	277
#endif

static void (*CMirrors__RenderMirrorBuffer_orig)(void);
static void *mirrorCompositePS = NULL;
static bool  mirrorPSLoadTried = false;

// PS constant c0/c1 shadow - "snapshot once" (AN9 row 13). The composite
// saves c0/c1, overwrites them for Mirror_Composite and restores them. At
// this fixed point in the frame the baseline is stable, so the pair is read
// from the device ONCE and the shadow is what the finally writes back every
// frame; the slow GetPixelShaderConstantF never re-runs. The restore Set is
// kept, so the pass still hands a valid baseline back each frame, and the
// next consumer (RenderScene's shaders) owns c0/c1 before it draws.
//
// SELF-HEALING (AN9/R5 - no external caller required): the snapshot is KEYED
// on the device it was read from (s_psConstShadowDevice) and dropped while
// the device is in a lost/reset window, so a D3D9 Reset can never leave a
// stale baseline behind. MirrorResetShaderLatches stays as the explicit
// reset entry, but correctness no longer depends on anyone calling it. Only
// the raw device-register cache (not a render state) is elided - no rw/driver
// layer is involved.
static float s_psConstShadow[8] = {};
static bool  s_psConstShadowValid = false;
static IDirect3DDevice9 *s_psConstShadowDevice = NULL;

// Drop the snapshot-once shadow when it can no longer be trusted:
//   - the device OBJECT changed (recreated after device loss): the registers
//     belong to the old device, a compare is enough (waterPipe.cpp SyncDevice
//     idiom);
//   - the device is lost / needs Reset (alt-tab, mode switch): Reset zeroes
//     every shader constant, so the held pair is about to be meaningless
//     (TestCooperativeLevel is cheap and only consulted while a snapshot is
//     actually held).
// The next composite re-reads c0/c1 from the live device, so the latch heals
// itself with no caller. Called from MirrorPass_Composite inside the SEH span
// with POD locals only (C2712-safe).
static void
MirrorPSConstShadowSync(IDirect3DDevice9 *dev)
{
	if(!s_psConstShadowValid)
		return;
	if(dev != s_psConstShadowDevice ||
	   (dev && dev->TestCooperativeLevel() != D3D_OK)){
		s_psConstShadowValid = false;
		s_psConstShadowDevice = NULL;
	}
}

// ============================================================
// The composite - overdraw of the vanilla fullscreen quad through
// Mirror_Composite.ps (s0 = CMirrors::pBuffer).
//
// Vertex contract (Mirror_Composite.hlsl header): v0.xy = NDC of the
// final screen position ([-1..1], y down); c0 = (rcpW, colourScale,
// alpha, 0); c1 = (0.5, 0.5, 0, 0). Corner order matches the game's
// else-branch quad: TL, BL, BR, TR with UVs {1,0}{1,1}{0,1}{0,0} - the
// shader's 0.5-/+0.5*ndc reproduces those exactly for the screen-aligned
// quad (u = 1-x/W, v = y/H).
// ============================================================

bool
MirrorPass_Composite(void)
{
	// Lineage gate (:676): mirrorDistortionFix is the master switch for
	// the distortion path. 0 (default) = stand down, the game's fixed-UV
	// blit is the output; 1 = projective overdraw below. The hook already
	// gates before calling, but the composite is exported (mirrorPass.h)
	// and a direct caller must not bypass the config.
	if(!config || !config->mirrorDistortionFix){
		if(dbglog_throttle("mirror_composite_gate"))
			dbglog("[MirrorPass] composite gate: mirrorDistortionFix off (config=%p) - distortion path disabled",
				(void*)config);
		return false;
	}

	// Lazy one-shot shader load (makePS logs every failure - no spam).
	if(!mirrorPSLoadTried){
		mirrorPSLoadTried = true;
		makePS(IDR_MIRROR_COMPOSITE, &mirrorCompositePS);
	}
	if(!mirrorCompositePS){
		// Instrumentation (additive, throttled): the composite could not
		// run because the shader resource is missing - the vanilla blit
		// stands (reported by the absence of the ran-log below).
		if(dbglog_throttle("mirror_nops"))
			dbglog("[MirrorPass] composite skipped: IDR_MIRROR_COMPOSITE unavailable (sh=%p)", (void*)mirrorCompositePS);
		return false;
	}

	RwCamera *cam = Scene.camera;
	if(!cam) return false;
	RwRaster *screenRas = RwCameraGetRaster(cam);
	if(!screenRas) return false;
	// Size-zero / device guards (audit): a degenerate camera raster (0 or
	// negative dimensions after a failed camera update / interrupted reset)
	// would emit a zero-area quad and feed a 0/0 screen dimension into the
	// Im2D coordinate mapping, and with no live device the RwD3D9 draw
	// below has nothing to bind to (gate MirrorBufferGate does NOT check
	// d3d9device - its probe fails open). Bail cleanly BEFORE the SEH span
	// so the game's vanilla blit stands untouched.
	if(screenRas->width <= 0 || screenRas->height <= 0){
		if(dbglog_throttle("mirror_zero_screen"))
			dbglog("[MirrorPass] composite skipped: camera raster %dx%d (degenerate, size-zero guard)",
				screenRas->width, screenRas->height);
		return false;
	}
	if(!d3d9device){
		if(dbglog_throttle("mirror_nodevice"))
			dbglog("[MirrorPass] composite skipped: d3d9device NULL (device guard)");
		return false;
	}

	// BB12: pBuffer validity + completed-pre-pass/content gate (block
	// above). A skip keeps the game's own blit output untouched - the
	// opaque overdraw would otherwise paint an unrendered buffer black.
	RwRaster *mirrorRas = CMirrors__pBuffer;
	unsigned probeLuma = 0;
	bool probeRan = false;
	const MirrorSkipReason skip = MirrorBufferGate(mirrorRas, cam, &probeLuma, &probeRan);
	if(skip != MIRROR_SKIP_NONE){
		// One throttled line, naming the condition that fired (AGENTS.md
		// logging doctrine: per-frame path -> throttled).
		if(dbglog_throttle("mirror_skip"))
			dbglog("[MirrorPass] composite skipped: %s (pBuffer=%p %dx%d pZBuffer=%p TypeOfMirror=%d refl=%d restored=%d probed=%d maxLuma=%u)",
				MirrorSkipReasonName(skip), (void*)mirrorRas,
				mirrorRas ? mirrorRas->width : 0, mirrorRas ? mirrorRas->height : 0,
				(void*)CMirrors__pZBuffer, (int)CMirrors__TypeOfMirror,
				(int)CMirrors__bRenderingReflection, (int)CMirrors__d3dRestored,
				(int)probeRan, probeLuma);
		return false;
	}

	// C2712: POD-only locals around __try. Hoisted so no SEH edge can
	// skip an initialization (C2360).
	RwIm2DVertex verts[4];
	RwImVertexIndex indices[6] = { 0, 1, 2, 0, 2, 3 };
	float w = (float)screenRas->width;
	float h = (float)screenRas->height;
	float nearz = RwIm2DGetNearScreenZ();
	float nearclip = RwCameraGetNearClipPlane(cam);
	if(!(nearclip > 1e-7f)) nearclip = 1e-7f;	// division safety
	float recipz = 1.0f / nearclip;
	// c0: rcpW = 1 (screen-aligned quad clip w), colourScale 1, alpha 1,
	// maskEnable 0 (no s1 mask is bound in this tree - the shader then
	// skips the mask sample and outputs the plain mirror colour).
	float c0[4] = { 1.0f, 1.0f, 1.0f, 0.0f };
	float c1[4] = { 0.5f, 0.5f, 0.0f, 0.0f };
	// third-layer snapshot: PS constants c0/c1 (2 registers)
	float savedPSConsts[8] = {};	// zero-init: copied into the restore struct even when the Get failed (flag-guarded consumer)
	bool savedPSConstsValid = false;
	DWORD rawGeom[9] = {};		// zero-init: same copy-unconditionally pattern as savedPSConsts
	bool rawGeomSaved = false;
	bool pushedStates = false;
	// POD fault latch: the inner __except swallows a renderer fault but the
	// outer __finally still restores. volatile so the write in the handler is
	// guaranteed visible to the return below across the SEH edge.
	volatile int faulted = 0;

	// ---- L1 entry captures (the baseline this pass must hand back) ----
	// The composite runs immediately after the game's RenderMirrorBuffer,
	// so the rw cache holds that function's post-blit baseline. Capturing
	// here makes the composite neutral: whatever the vanilla function left
	// (and whatever the caller had for states vanilla does not touch) is
	// handed back exactly. Pre-seeded with the vanilla baseline so a
	// failed/foreign Get keeps the pre-audit behaviour.
	// FILTER is domain-sanitized (a bad enum would index the driver's
	// conversion table out of bounds, same class as rw BLENDFACTOR(14)).
	RwUInt32 savedFilter = (RwUInt32)rwFILTERLINEAR;
	RwUInt32 savedFog = (RwUInt32)FALSE;
	RwUInt32 savedZTest = (RwUInt32)TRUE;
	RwUInt32 savedZWrite = (RwUInt32)TRUE;
	RwUInt32 savedVtxAlpha = (RwUInt32)FALSE;
	RwUInt32 savedSrcBlend = (RwUInt32)rwBLENDSRCALPHA;
	RwUInt32 savedDstBlend = (RwUInt32)rwBLENDINVSRCALPHA;
	void *savedTexRaster = NULL;
	void *savedIm2dOverride = overrideIm2dPixelShader;
	RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &savedFilter);
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &savedFog);
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &savedZTest);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &savedZWrite);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &savedVtxAlpha);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &savedSrcBlend);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &savedDstBlend);
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &savedTexRaster);
	if(savedFilter < (RwUInt32)rwFILTERNEAREST ||
	   savedFilter > (RwUInt32)rwFILTERLINEARMIPLINEAR)
		savedFilter = (RwUInt32)rwFILTERLINEAR;

	// Corner table: screen pos (x,y) + the NDC the shader folds into UVs.
	static const float px[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	static const float py[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
	static const float nx[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
	static const float ny[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	for(int i = 0; i < 4; i++){
		RwIm2DVertex *v = &verts[i];
		RwIm2DVertexSetScreenX(v, px[i] * w);
		RwIm2DVertexSetScreenY(v, py[i] * h);
		RwIm2DVertexSetScreenZ(v, nearz);
		RwIm2DVertexSetRecipCameraZ(v, recipz);
		RwIm2DVertexSetIntRGBA(v, 255, 255, 255, 255);
		RwIm2DVertexSetU(v, nx[i], recipz);
		RwIm2DVertexSetV(v, ny[i], recipz);
	}

	// Nested SEH (envmap RenderReflectionMap_leeds idiom): sibling
	// __except+__finally on one __try is illegal MSVC - the inner
	// __try/__except swallows+logs renderer faults, the outer __finally
	// restores on EVERY exit (normal, swallowed fault, fault in the
	// handler itself).
	__try {
		__try {
			// Layer 2: raw D3D9 geom block (blend/Z/cull family) - the pass
			// writes SRCBLEND/DESTBLEND/VERTEXALPHA/Z*/FOG through the rw
			// cache, but the snapshot is the airtight floor.
			rawGeomSaved = SaveRawGeomStates(rawGeom);
			// Snapshot-once: only the first successful read touches the
			// device; afterwards the shadow IS the baseline the finally
			// restores. A failed read leaves the shadow invalid so it is
			// retried next frame (never a silent stale baseline), and
			// MirrorPSConstShadowSync drops the snapshot when the device was
			// replaced or is in a lost/reset window - a Reset heals here with
			// no external caller.
			IDirect3DDevice9 *dev = d3d9device;
			MirrorPSConstShadowSync(dev);
			if(dev && !s_psConstShadowValid)
				s_psConstShadowValid =
					SUCCEEDED(dev->GetPixelShaderConstantF(0, s_psConstShadow, 2));
			if(s_psConstShadowValid)
				s_psConstShadowDevice = dev;
			savedPSConstsValid = s_psConstShadowValid;
			for(int i = 0; i < 8; i++) savedPSConsts[i] = s_psConstShadow[i];

			// Exactly the state set the game's own blit uses - opaque
			// replace of the same quad. Arm BEFORE the writes: the restore
			// assigns this same baseline, so running it after a
			// mid-sequence fault is safe, while NOT running it would leak
			// partial blend/Z state.
			pushedStates = true;
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
			// Lineage used Transparency_SetZEnabled(false); that module is
			// not in this tree - the coherent 3-layer equivalent is a raw
			// ZENABLE write through pipeDeviceStateSet (L1 rw twin
			// rwRENDERSTATEZTESTENABLE + L2 + L3).
			pipeDeviceStateSet(D3DRS_ZENABLE, D3DZB_FALSE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)mirrorRas);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);

			RwD3D9SetPixelShaderConstant(0, c0, 1);
			RwD3D9SetPixelShaderConstant(1, c1, 1);
			overrideIm2dPixelShader = mirrorCompositePS;
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, verts, 4, indices, 6);
			overrideIm2dPixelShader = nil;
		} __except(EXCEPTION_EXECUTE_HANDLER){
			// A swallowed fault means the overdraw did NOT complete - latch
			// it so the caller sees false instead of a phantom "drew".
			faulted = 1;
			// Per-frame path - throttled (AGENTS.md logging doctrine).
			if(dbglog_throttle("mirror_composite_fault"))
				dbglog("[MirrorPass] composite FAULT code=0x%08X - vanilla blit stands",
					GetExceptionCode());
		}
	} __finally {
		// Finally-style restore on EVERY exit (normal, fault, fault-in-handler).
		// Hand the caller's Im2D-override value back verbatim - a hardcoded
		// `= nil` would silently drop a non-nil caller override.
		overrideIm2dPixelShader = savedIm2dOverride;
		// Guarded restore: a fault during unwind (device lost) would
		// otherwise terminate the process - C2702 forbids __except inside
		// __finally, so the swallow+log lives in MirrorPass_CompositeRestore
		// (own SEH).
		MirrorCompositeSaved restore;
		restore.pushedStates = pushedStates;
		restore.rawGeomSaved = rawGeomSaved;
		restore.savedPSConstsValid = savedPSConstsValid;
		for(int i = 0; i < 9; i++) restore.rawGeom[i] = rawGeom[i];
		for(int i = 0; i < 8; i++) restore.savedPSConsts[i] = savedPSConsts[i];
		restore.savedFilter = savedFilter;
		restore.savedFog = savedFog;
		restore.savedZTest = savedZTest;
		restore.savedZWrite = savedZWrite;
		restore.savedVtxAlpha = savedVtxAlpha;
		restore.savedSrcBlend = savedSrcBlend;
		restore.savedDstBlend = savedDstBlend;
		restore.savedTexRaster = savedTexRaster;
		MirrorPass_CompositeRestore(&restore);
		// Instrumentation (additive, throttled): confirm the restore layers
		// all ran after the composite draw - reads the flags set above,
		// changes nothing.
		if(dbglog_throttle("mirror_state_restore"))
			dbglog("[MirrorPass] composite state restore: pushedStates=%d rawGeomSaved=%d psConstsValid=%d overrideRestored=%d "
				"(filter=%u fog=%u ztest=%u zwrite=%u vtxAlpha=%u srcBlend=%u dstBlend=%u texRaster=%p; "
				"RT/depth-stencil/viewport/scissor untouched - state-only composite blinds pBuffer as s0, no RT write)",
				(int)pushedStates, (int)rawGeomSaved, (int)savedPSConstsValid,
				(int)(overrideIm2dPixelShader == savedIm2dOverride),
				(unsigned)savedFilter, (unsigned)savedFog, (unsigned)savedZTest,
				(unsigned)savedZWrite, (unsigned)savedVtxAlpha,
				(unsigned)savedSrcBlend, (unsigned)savedDstBlend,
				savedTexRaster);
	}
	// true only when the overdraw ran to completion - a fault swallowed by the
	// inner __except reports false (the vanilla blit stands).
	return !faulted;
}

// ============================================================
// The hook - CMain::Render's call to CMirrors::RenderMirrorBuffer
// (0x53EABA). Always runs the game's function, then decides whether to
// overdraw its fullscreen blit with the projective composite.
// ============================================================
static void
MirrorPass_RenderMirrorBuffer(void)
{
	// Cull span guard (authoritative post-span re-assert). The game runs
	// this whole call with CULLNONE and restores it through an L1-only
	// RwRenderStateSet, while our pipe callbacks inside the span preserve
	// NONE on all three layers and the composite's raw-geom restore can
	// leave the device on NONE. pipeEnterCullMode() records the entry mode
	// (clamped NONE/BACK), forces it on ALL THREE layers, and
	// pipeExitCullMode(saved) re-asserts it at every exit below (4 early
	// returns + the fallthrough tail = 5 sites) and in the orig-call
	// __finally on a fault, so the pair is balanced on every invocation.
	RwUInt32 savedCull = pipeEnterCullMode();
	// Depth span guard: capture the pre-span depth trio (see
	// MirrorPass_DepthScopeBegin header) so a span that leaves the device
	// with ZENABLE/ZFUNC/ZWRITE off is repaired at exit. The snapshot is a
	// per-invocation local (POD), never a shared static slot.
	MirrorDepthSnap depthSnap;
	bool depthSnapValid = MirrorPass_DepthScopeBegin(&depthSnap);

	// Instrumentation (additive, throttled): the displayed gate inputs at
	// hook entry - TypeOfMirror drives the whole decision.
	if(dbglog_throttle("mirror_entry"))
		dbglog("[MirrorPass] hook: TypeOfMirror=%d mirrorDistortionFix=%d STAIRS=%d bFudgeNow=%d pBuffer=%p",
			(int)CMirrors__TypeOfMirror,
			config ? (int)config->mirrorDistortionFix : -1,
			(int)(CMirrors__MirrorFlags & MIRROR_FLAG_STAIRS),
			(int)bFudgeNow, (void*)CMirrors__pBuffer);

	// ---- band fix: capture + FFP-force BEFORE the vanilla blit ----
	// One-shot [mirror] receipt: the stale pair the blit would have run
	// with, captured (AddRef'd by Get*) on the first mirror-active frame
	// - before that, no pre-pass has run and the pair is meaningless.
	// The handles are deliberately NOT re-bound (leave-FFP doctrine, see
	// MirrorPass_ForceFFP); they are released on every exit path below.
	IDirect3DVertexShader9 *staleVS = NULL;
	IDirect3DPixelShader9  *stalePS = NULL;
	IDirect3DBaseTexture9  *staleS0 = NULL;
	static bool s_blitReceiptDone = false;
	if(!s_blitReceiptDone &&
	   CMirrors__TypeOfMirror != MIRROR_TYPE_NONE &&
	   d3d9device){
		s_blitReceiptDone = true;
		d3d9device->GetVertexShader(&staleVS);
		d3d9device->GetPixelShader(&stalePS);
		d3d9device->GetTexture(0, &staleS0);
		dbglog("[MirrorPass] blit site 0x53EABA: staleVS=%p stalePS=%p s0=%p -> FFP force applied (raw VS/PS NULL + seeds 0x8E2448/0x8E244C=NULL), leave-FFP on exit",
			(void*)staleVS, (void*)stalePS, (void*)staleS0);
	}
	MirrorPass_ForceFFP();

	// 1. game first - full behavioural parity (8-track screens, trailing
	//    stadium quad, state baseline).
	// Trailing-quad detection snapshot, taken BEFORE the game function: the
	// post comparison below sees exactly what the span wrote to the shared
	// Im3D TempBuffer (see the MirrorIm3DSnap block - detection, not the
	// 50 m sphere proxy).
	MirrorIm3DSnap im3dPre;
	MirrorIm3DSnapCapture(&im3dPre);
	bool originalRan = false;
	// The game function is the one large unguarded chunk inside the spans. A
	// fault there would unwind past this frame and leave the cull/depth spans
	// unbalanced (the normal-path Ends below would never run), so close them
	// in a __finally. AbnormalTermination() is true only when the __try left
	// abnormally (fault) - on the normal path the spans stay open for the
	// composite and the existing per-path Ends do the balancing, exactly once.
	__try {
		if(CMirrors__RenderMirrorBuffer_orig){
			CMirrors__RenderMirrorBuffer_orig();
			originalRan = true;
		}
	} __finally {
		if(AbnormalTermination()){
			// Fault: balance both spans, release the AddRef'd FFP captures
			// and close the state receipt, then let the exception propagate.
			// (Release used to be skipped "to avoid device calls in the
			// unwind" - that leaked the three COM references for the rest of
			// the process. MirrorPass_FaultExit releases first through its own
			// SEH-guarded helper and guards the remaining device calls, so the
			// unwind can neither leak nor terminate.) Declared in
			// mirror_spans.cpp (mirror_internal.h is outside this lane's
			// write scope - local-declaration idiom).
			MirrorPass_FaultExit(staleVS, stalePS, staleS0, &depthSnap, depthSnapValid, savedCull);
		}
	}
	MirrorIm3DSnap im3dPost;
	MirrorIm3DSnapCapture(&im3dPost);
	const bool trailingQuadDrew = MirrorIm3DSnapChanged(&im3dPre, &im3dPost);

	// One-shot discriminator (next-run forensics): the device state right
	// after the game's function returns. NULL/NULL = the FFP force held
	// through the span (span holds only FFP consumers - exe-verified);
	// non-NULL = something inside the span re-bound object-pipe shaders
	// (would falsify the outside-the-span structure and demand a finer
	// hook at the blit call site 0x72627F).
	static bool s_postOrigReceiptDone = false;
	if(originalRan && !s_postOrigReceiptDone &&
	   CMirrors__TypeOfMirror != MIRROR_TYPE_NONE &&
	   d3d9device){
		s_postOrigReceiptDone = true;
		IDirect3DVertexShader9 *postVS = NULL;
		IDirect3DPixelShader9  *postPS = NULL;
		d3d9device->GetVertexShader(&postVS);
		d3d9device->GetPixelShader(&postPS);
		dbglog("[MirrorPass] post-orig device state: VS=%p PS=%p (NULL/NULL = FFP force held through the span)",
			(void*)postVS, (void*)postPS);
		if(postVS) postVS->Release();
		if(postPS) postPS->Release();
	}

	// 2. gates (cheap int reads, no RW calls - default-off costs one
	//    branch per frame, and only while a mirror is even active does
	//    the function run at all).
	if(!config || !config->mirrorDistortionFix){
		// Instrumentation (additive, throttled): fix off / no config -
		// no overdraw, vanilla output stands.
		if(dbglog_throttle("mirror_gate_fixoff"))
			dbglog("[MirrorPass] gate: mirrorDistortionFix off (config=%p) - no composite overdraw",
				(void*)config);
		// Shared span exit: leave-FFP + depth End + cull re-assert.
		MirrorPass_SpanExit(staleVS, stalePS, staleS0, &depthSnap, depthSnapValid, savedCull);
		return;
	}
	if(CMirrors__TypeOfMirror == MIRROR_TYPE_NONE){
		// Instrumentation (additive, throttled).
		if(dbglog_throttle("mirror_gate_none"))
			dbglog("[MirrorPass] gate: TypeOfMirror=MIRROR_TYPE_NONE - no mirror active, no composite overdraw");
		MirrorPass_SpanExit(staleVS, stalePS, staleS0, &depthSnap, depthSnapValid, savedCull);
		return;
	}
	// 8-track / fudged path drew Im3D screens instead of the blit - no
	// fullscreen quad to correct.
	if((CMirrors__MirrorFlags & MIRROR_FLAG_STAIRS) || bFudgeNow){
		// Instrumentation (additive, throttled).
		if(dbglog_throttle("mirror_gate_stairs"))
			dbglog("[MirrorPass] gate: 8-track/fudge path (STAIRS=%d bFudgeNow=%d MirrorFlags=0x%02X) - Im3D screens, no composite overdraw",
				(int)(CMirrors__MirrorFlags & MIRROR_FLAG_STAIRS), (int)bFudgeNow,
				(unsigned)CMirrors__MirrorFlags);
		MirrorPass_SpanExit(staleVS, stalePS, staleS0, &depthSnap, depthSnapValid, savedCull);
		return;
	}
	// Trailing Im3D quad guard (detected, not predicted - see the
	// MirrorIm3DSnap block): the game draws world-space geometry with the
	// mirror texture after its blit; don't bury it. trailingQuadDrew is
	// definitive (the span wrote the Im3D TempBuffer). Unchanged content is
	// not proof of absence, so the game's own sphere test remains as the
	// conservative fallback for that case only.
	bool standDown = trailingQuadDrew;
	float stadiumDistSq = -1.0f;
	if(!standDown){
		CVector cam = TheCamera.GetPosition();
		float dx = cam.x - kMirrorStadiumQuadX;
		float dy = cam.y - kMirrorStadiumQuadY;
		float dz = cam.z - kMirrorStadiumQuadZ;
		stadiumDistSq = dx*dx + dy*dy + dz*dz;
		standDown = stadiumDistSq < kMirrorStadiumQuadRadiusSq;
	}
	if(standDown){
		// Instrumentation (additive, throttled).
		if(dbglog_throttle("mirror_gate_stadium"))
			dbglog("[MirrorPass] gate: trailing quad detected=%d (post Im3D verts=%u idx=%u) / stadium sphere distSq=%.1f - no composite overdraw",
				(int)trailingQuadDrew, (unsigned)im3dPost.vertsStored,
				(unsigned)im3dPost.indicesStored, stadiumDistSq);
		MirrorPass_SpanExit(staleVS, stalePS, staleS0, &depthSnap, depthSnapValid, savedCull);
		return;
	}

	// 3. overdraw the vanilla blit with the per-pixel projective fetch.
	// Instrumentation (additive, throttled): every gate passed.
	if(dbglog_throttle("mirror_gates_passed"))
		dbglog("[MirrorPass] gates passed (TypeOfMirror=%d STAIRS=0 bFudgeNow=0) - composite overdraw running",
			(int)CMirrors__TypeOfMirror);
	bool composed = MirrorPass_Composite();
	// Instrumentation (additive, throttled): did the overdraw actually
	// draw? false means a pre-flight bail (no camera/raster/buffer).
	if(dbglog_throttle("mirror_composite_ran"))
		dbglog("[MirrorPass] composite overdraw ran=%d (PS=IDR_MIRROR_COMPOSITE sh=%p screen=%dx%d mirror=%p %dx%d)",
			(int)composed, (void*)mirrorCompositePS,
			Scene.camera && RwCameraGetRaster(Scene.camera) ? RwCameraGetRaster(Scene.camera)->width : 0,
			Scene.camera && RwCameraGetRaster(Scene.camera) ? RwCameraGetRaster(Scene.camera)->height : 0,
			(void*)CMirrors__pBuffer,
			CMirrors__pBuffer ? CMirrors__pBuffer->width : 0,
			CMirrors__pBuffer ? CMirrors__pBuffer->height : 0);

	// Span exit (fallthrough) - same shared sequence as every early return.
	// The leave-FFP leg runs AFTER the composite's own restore: the
	// composite PS is already NULLed through the rw cache by
	// MirrorPass_CompositeRestore, so the raw re-assert is a pinned-layer
	// no-op that still guarantees the leave-FFP contract here.
	MirrorPass_SpanExit(staleVS, stalePS, staleS0, &depthSnap, depthSnapValid, savedCull);
}

// ============================================================
// Explicit shader-latch reset - kept for deliberate resets.
// LIFECYCLE: a D3D9 shader object does NOT belong to the device - it
// SURVIVES IDirect3DDevice9::Reset (unlike textures/surfaces, which are
// D3DPOOL_DEFAULT resources and must be released before Reset). The
// cached handle is therefore still a live COM reference here, so it
// must be RELEASED before the pointer is cleared - a bare `= NULL`
// leaks that reference for the rest of the process (SI6 #5). After the
// Release the handle is dropped and the lazy one-shot load is re-armed,
// so the next composite re-creates it through makePS from the same
// RCDATA resource; if that reload fails, the !mirrorCompositePS gate in
// MirrorPass_Composite falls back to the vanilla blit.
//
// SELF-HEALING (AN9/R5): this function is no longer a correctness
// dependency. The only genuinely Reset-volatile state is the one-shot
// s_psConstShadow snapshot, and it is now keyed on the device it was read
// from (MirrorPSConstShadowSync), so a Reset - device recreation or a
// lost/reset window - invalidates it from inside MirrorPass_Composite with
// no external caller. The release-only Reset hook lives in postfx.cpp
// (PostFX_DeviceResetHook); this entry stays for explicit resets (and for
// callers that want to force a shader reload).
// ============================================================
void
MirrorResetShaderLatches(void)
{
	if(mirrorCompositePS)
		((IDirect3DPixelShader9*)mirrorCompositePS)->Release();
	mirrorCompositePS = NULL;
	mirrorPSLoadTried = false;
	// The snapshot-once c0/c1 shadow belongs to the device state - drop it
	// (and its device key) so the next composite re-reads the fresh device
	// registers.
	s_psConstShadowValid = false;
	s_psConstShadowDevice = NULL;
}

// ============================================================
// Install - call from main.cpp installDeferredHooks() (after
// envmaphooks). Idempotent on its own so a double install can never
// stack hooks. The InterceptCall target is CMain::Render's CALL to
// CMirrors::RenderMirrorBuffer at 0x53EABA (the instruction right
// before the RenderScene call hooked at 0x53EABF in main.cpp:2758).
//
// BYTE-VERIFIED INSTALL (coronaShield.cpp / spriteFlushShield.cpp
// pattern): InterceptCall is SILENT on a bad site - it rewrites the
// rel32 of WHATEVER instruction spans 0x53EABA+1..+4 - so a drifted exe
// would be corrupted with no diagnostic. The site is therefore required
// to be an E8 CALL whose extracted target is exactly
// CMirrors::RenderMirrorBuffer before anything is patched.
//
// Expected target evidence (gta_sa.exe 1.0 US, read directly):
//   0x53EABA: E8 D1 75 1E 00   call 0x726090  CMirrors::RenderMirrorBuffer
//   0x53EABF: E8 7C F4 FF FF   call 0x53DF40  RenderScene
// The second instruction is the call main.cpp:2758 hooks as
// RenderScene, so the 0x53EABA+5 == 0x53EABF adjacency is cross-checked
// against a known hook site instead of being asserted in a comment.
// Only 0x53EABA is gated on: it is the instruction InterceptCall
// rewrites, and by install time main.cpp has already re-targeted
// 0x53EABF, so that site is no longer 0x53DF40 at runtime.
//
// On MISMATCH: the intercept is SKIPPED (nothing is patched), the
// mirror pass stays INACTIVE (its hook body never runs, so no state
// span is ever entered), and the vanilla mirror blit is kept intact.
// ============================================================
void
mirrorPass_init(void)
{
	static bool s_installed = false;
	if(s_installed) return;
	s_installed = true;

	const DWORD site = 0x53EABA;
	const DWORD expectTarget = 0x726090;	// CMirrors::RenderMirrorBuffer
	const BYTE op = *(const BYTE *)site;
	DWORD target = 0;
	if(op == 0xE8)
		target = *(const DWORD *)(site + 1) + site + 5;
	const bool ok = (op == 0xE8 && target == expectTarget);
	if(!ok){
		dbglog("[MirrorPass] install site 0x%08X op=%02X orig=%08X MISMATCH "
		       "(expect op=E8 orig=%08X = CMirrors::RenderMirrorBuffer) - "
		       "intercept SKIPPED, mirror pass INACTIVE, vanilla mirror blit kept",
		       (unsigned)site, (unsigned)op, (unsigned)target, (unsigned)expectTarget);
		return;
	}

	InterceptCall(&CMirrors__RenderMirrorBuffer_orig, MirrorPass_RenderMirrorBuffer, site);
	dbglog("[MirrorPass] hook installed at 0x53EABA (CMirrors::RenderMirrorBuffer call site, orig=%08X verified), mirrorDistortionFix=%d",
		(unsigned)target, config ? (int)config->mirrorDistortionFix : -1);
}

// ============================================================
// WIRING (outside this module - no edits made here):
//   resources/resource.h   #define IDR_MIRROR_COMPOSITE 277
//   resources/resource.rc  IDR_MIRROR_COMPOSITE RCDATA "cso/Mirror_Composite.cso"
//   shaders/ps/Mirror_Composite.hlsl  (entry main, ps_3_0; fast_build.py
//                          globs shaders/ps/*.hlsl -> cso/Mirror_Composite.cso)
//   src/core/main.cpp      mirrorPass_init() in installDeferredHooks()
//                          after envmaphooks() (main.cpp:2694; insert at
//                          :2695, before the "envmaphooks done" log)
//   src/render/postfx.cpp  the release-only device Reset hook
//                          (PostFX_DeviceResetHook) - NOT required for the
//                          mirror latches: the c0/c1 shadow is device-keyed
//                          and self-heals inside MirrorPass_Composite
// ============================================================
