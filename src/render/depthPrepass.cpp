// depthPrepass.cpp - quarter-res depth-only geometry prepass (SSAO depth).
//
// The INTZ depth hook was removed (2026-12-20, user decision): this is the
// non-hooking depth source that replaces it. The PBR building callback draws
// each mesh once more through this prepass, reusing its bound PBR vertex
// shader and already-uploaded WVP (VS c0-c3) plus DepthPrepass.hlsl. We render
// into our OWN quarter-res R32F colour RT (A8R8G8B8 fallback) with a matching
// non-MSAA depth-stencil for correct nearest-surface resolution, then publish
// that RT as the g_ssaoDepthTex alias. The depth-stencil is stencil-LESS by
// preference (D24X8, then D32): the stencil bits are never sampled and stencil
// state is forced off while it is bound. Only if the driver rejects both do we
// fall back to D24S8 (then D16), in which case the never-sampled stencil is
// cleared once on first bind. No game depth-stencil is read, bound as a
// texture, or substituted.
//
// Fail-closed doctrine: a creation/bind fault logs ONE line and leaves the
// SSAO depth source NULL - every SSAO consumer already bails on NULL, so the
// effect degrades to off instead of reading garbage.
//
// SEH: every RT/DS switch is fenced with __try/__except and the enclosing
// functions keep only POD locals (C2712-safe). Render states changed here are
// saved raw from the device and restored exactly, so the RW cache (untouched)
// and the device agree again after QuarterDepth_End.

#include "depthPrepass.h"
#include "skygfx.h"
#include "postfx.h"	// GetScreenSize - trusted screen-size cache

#include <d3d9.h>
#include <string.h>

// postfx_depth.cpp - the SINGLE OWNER of the alias holder (2026-12-26
// dedupe); read here ONLY for the bounded [DepthSrc] receipt (published
// state), never dereferenced or released.
extern IDirect3DTexture9 *g_ssaoDepthTex;
extern IDirect3DSurface9 *g_ssaoDepthSurf;

// pipelinecommon.cpp - creates a pixel shader from an RCDATA resource.
void makePS(int res, void **sh);

// postfx_depth.cpp - publish/clear the borrowed SSAO depth alias. It never
// Releases the pointers: depthPrepass.cpp owns the surface while it is
// published (and clears the alias before freeing - see
// QuarterDepth_ReleaseResources/TargetCreate).
extern void SSAO_PublishDepthAlias(IDirect3DTexture9 *tex, IDirect3DSurface9 *surf);

// ============================================================
// Targets
// ============================================================
static IDirect3DTexture9 *s_depthTex = NULL;
static IDirect3DSurface9 *s_depthSurf = NULL;	// RT surface of s_depthTex
static IDirect3DSurface9 *s_depthStencil = NULL;	// non-MSAA DS, same size
static int s_depthW = 0;
static int s_depthH = 0;
static D3DFORMAT s_depthFmt = D3DFMT_UNKNOWN;
// Chosen depth-stencil format and whether it carries (never-sampled) stencil
// bits. D24S8/D15S1 are the only fallbacks with a stencil; their stencil is
// cleared once on first bind (s_dsStencilDirty) because a bound-but-uncleared
// stencil is a latent state hazard.
static D3DFORMAT s_dsFmt = D3DFMT_UNKNOWN;
static bool s_dsHasStencil = false;
static bool s_dsStencilDirty = false;

static void *s_prepassPS = NULL;
static bool s_prepassPSLoaded = false;

// Frame stamp for the once-per-frame clear: the game can render several
// cameras per frame (reflections), but the prepass only runs for the main
// camera (see buildingPipe gate), so a plain frame stamp is enough.
static unsigned s_clearedFrame = 0xFFFFFFFFu;

// One-shot failure log (never spam the log from a per-mesh path).
static bool s_failLogged = false;

// Per-device transition flags for the bounded [DepthSrc] receipt: the prepass
// Begin/End path runs once per mesh, so PUBLISH/READY may only be reported
// when the published alias / ready state actually changes (the old code
// ping-ponged PUBLISH/READY every mesh until the 32-line cap - 30+ log lines
// on the first frame).
static bool s_publishedNoted = false;
static bool s_readyNoted = false;

// Per-frame target-creation backoff: a persistent failure (unsupported
// format/OOM) would otherwise retry 2 CreateTexture + 4 CreateDepthStencil
// calls on EVERY prepass mesh of the frame. One attempt per frame and size;
// cleared on success, resolution change and device release.
static bool s_createFailed = false;
static unsigned s_createFailFrame = 0;
static int s_createFailW = 0, s_createFailH = 0;

// ============================================================
// Saved render state (POD only - the functions below use __try)
// ============================================================
struct QuarterDepthSaved {
	bool active;
	IDirect3DSurface9 *rt;
	IDirect3DSurface9 *ds;
	D3DVIEWPORT9 vp;
	DWORD zEnable, zWrite, zFunc;
	DWORD alphaTest, alphaBlend;
	DWORD colorWrite, srgbWrite, cullMode;
	DWORD stencil, scissor;
	// PS constants c220-c222 (DepthPrepass.hlsl depth basis: projAB, eyePos,
	// camAt). Saved/restored around the prepass draw so the prepass upload
	// cannot leak into any later pass (a pure device refuses the Get, in which
	// case they are left as the prepass wrote them). Per-register flags so a
	// partial save restores exactly the registers it actually captured.
	bool c220Saved, c221Saved, c222Saved;
	float c220[4], c221[4], c222[4];
	// c223 alpha-cutout params (alphaParams: x=enable, y=ref). Saved/restored so
	// the prepass alpha mode never leaks into later passes.
	bool c223Saved;
	float c223[4];
	// s0 sampler state (only touched/saved when alpha-cutout is active). The
	// texture binding itself is not ref-tracked here; the main mesh loop rebinds
	// stage 0 after the prepass bracket.
	bool samp0Saved;
	DWORD samp0Min, samp0Mag, samp0Mip, samp0AddrU, samp0AddrV;
};
static QuarterDepthSaved s_saved;

// Last valid c220-c222 basis (camera frame + near/far). Reused when the camera
// frame is missing or near/far is invalid, so the prepass never draws against
// constants left stale by another pass. Reset on device release.
static bool s_constCacheValid = false;
static float s_constCacheC0[4], s_constCacheC1[4], s_constCacheC2[4];

// Alpha-cutout mode (latched by QuarterDepth_SetAlphaClip, consumed by Begin).
// Default disabled so solid prepass draws stay bit-identical.
static bool s_alphaClipEnabled = false;
static float s_alphaClipRef = 0.5f;

// Finite test local to the c220-c222 upload (same idiom as fp_upload.cpp):
// NaN fails the self-compare, +/-Inf fails the FLT_MAX magnitude bound. A NaN
// or Inf in projAB/eyePos/camAt would ship straight into the depth shader
// (saturate(NaN) is implementation-defined -> black/garbage SSAO depth), and
// would poison the last-valid cache with the same value.
static bool QDFiniteFloat(float v)
{
	return (v == v) && v <= 3.402823466e+38f && v >= -3.402823466e+38f;
}

// ============================================================
// [DepthSrc] bounded receipt
// ============================================================
// One line per state transition of the depth producer (enabled/disabled,
// target create/fail, publish/clear, first ready bind, release, PS fail).
// Deduplicated on the full snapshot (event + reason + pointers + formats +
// alias state) and hard-capped per device, so the per-mesh Begin/End path can
// never flood the log. `published` reads the alias holder itself: 1 only when
// g_ssaoDepthTex is THIS prepass texture (the consumer-visible source).
enum {
	QD_EV_NONE = 0,
	QD_EV_DISABLED,
	QD_EV_PS_FAIL,
	QD_EV_CREATE,
	QD_EV_CREATE_FAIL,
	QD_EV_PUBLISH,
	QD_EV_READY,
	QD_EV_BIND_FAIL,
	QD_EV_RELEASE
};

static const char *QuarterDepth_DSName(D3DFORMAT fmt);
static const char *QuarterDepth_FmtName(D3DFORMAT fmt);

struct QuarterDepthReceiptSnap {
	int ev;
	const char *reason;
	int enabled, published, w, h, rtFmt, dsFmt, dsStencil;
	const void *tex, *surf, *ds, *alias;
};
static QuarterDepthReceiptSnap s_receiptLast;
static bool s_receiptHave = false;
static unsigned s_receiptLines = 0;

static const char *QuarterDepth_EvName(int ev)
{
	switch(ev){
	case QD_EV_DISABLED:    return "disabled";
	case QD_EV_PS_FAIL:     return "ps_fail";
	case QD_EV_CREATE:      return "create";
	case QD_EV_CREATE_FAIL: return "create_fail";
	case QD_EV_PUBLISH:     return "publish";
	case QD_EV_READY:       return "ready";
	case QD_EV_BIND_FAIL:   return "bind_fail";
	case QD_EV_RELEASE:     return "release";
	default:                return "none";
	}
}

static void QuarterDepth_Receipt(int ev, const char *reason)
{
	if(!reason) reason = "-";
	QuarterDepthReceiptSnap cur;
	cur.ev = ev;
	cur.reason = reason;
	cur.enabled = (config && (config->depthPrepassEnable || config->heightFogEnable)) ? 1 : 0;
	cur.published = (s_depthTex && g_ssaoDepthTex == s_depthTex) ? 1 : 0;
	cur.w = s_depthW;
	cur.h = s_depthH;
	cur.rtFmt = (int)s_depthFmt;
	cur.dsFmt = (int)s_dsFmt;
	cur.dsStencil = s_dsHasStencil ? 1 : 0;
	cur.tex = s_depthTex;
	cur.surf = s_depthSurf;
	cur.ds = s_depthStencil;
	cur.alias = g_ssaoDepthTex;
	if(s_receiptHave
	   && s_receiptLast.ev == cur.ev
	   && strcmp(s_receiptLast.reason, cur.reason) == 0
	   && s_receiptLast.enabled == cur.enabled
	   && s_receiptLast.published == cur.published
	   && s_receiptLast.w == cur.w && s_receiptLast.h == cur.h
	   && s_receiptLast.rtFmt == cur.rtFmt && s_receiptLast.dsFmt == cur.dsFmt
	   && s_receiptLast.dsStencil == cur.dsStencil
	   && s_receiptLast.tex == cur.tex && s_receiptLast.surf == cur.surf
	   && s_receiptLast.ds == cur.ds && s_receiptLast.alias == cur.alias)
		return;
	if(s_receiptLines >= 32)	// hard bound per device
		return;
	s_receiptLines++;
	s_receiptLast = cur;
	s_receiptHave = true;
	dbglog("[DepthSrc] event=%s enabled=%d source=%s tex=%p surf=%p ds=%p size=%dx%d rt=%s dsFmt=%s dsStencil=%s published=%d alias=%p reason=%s n=%u",
	       QuarterDepth_EvName(ev), cur.enabled,
	       (s_depthTex && s_depthSurf) ? "quarterPrepass" : "none",
	       (void*)s_depthTex, (void*)s_depthSurf, (void*)s_depthStencil,
	       s_depthW, s_depthH,
	       QuarterDepth_FmtName(s_depthFmt), QuarterDepth_DSName(s_dsFmt),
	       s_dsHasStencil ? "present" : "none",
	       cur.published, (void*)g_ssaoDepthTex, reason, s_receiptLines);
}

// ============================================================
// QuarterDepth_GetPS - lazy load of DepthPrepass.cso
// ============================================================
void *QuarterDepth_GetPS(void)
{
	if(!s_prepassPSLoaded){
		s_prepassPSLoaded = true;
		makePS(IDR_DEPTHPREPASSPS, &s_prepassPS);
		if(!s_prepassPS)
			QuarterDepth_Receipt(QD_EV_PS_FAIL, "makePS");
	}
	return s_prepassPS;
}

// ============================================================
// QuarterDepth_PublishToSSAO - alias feed (postfx_depth.cpp is the owner)
// ============================================================
void QuarterDepth_PublishToSSAO(void)
{
	// Only receipt when the consumer-visible alias actually changed (the
	// alias holder itself early-returns on an unchanged pointer pair).
	bool changed = (g_ssaoDepthTex != s_depthTex || g_ssaoDepthSurf != s_depthSurf);
	SSAO_PublishDepthAlias(s_depthTex, s_depthSurf);
	if(changed || s_publishedNoted != (s_depthTex != NULL)){
		s_publishedNoted = (s_depthTex != NULL);
		QuarterDepth_Receipt(QD_EV_PUBLISH, s_depthTex ? "published" : "cleared");
	}
}

// ============================================================
// QuarterDepth_ReleaseResources - device reset
// ============================================================
void QuarterDepth_ReleaseResources(void)
{
	// Drop the borrowed SSAO alias BEFORE releasing: the alias holder must
	// never release what we own, and a dangling alias is a use-after-free.
	SSAO_PublishDepthAlias(NULL, NULL);

	// A reset must never find a live RT/DS pair bound by us.
	if(s_saved.active)
		QuarterDepth_End();
	if(s_saved.rt){ s_saved.rt->Release(); s_saved.rt = NULL; }
	if(s_saved.ds){ s_saved.ds->Release(); s_saved.ds = NULL; }

	if(s_depthSurf){ s_depthSurf->Release(); s_depthSurf = NULL; }
	if(s_depthTex){ s_depthTex->Release(); s_depthTex = NULL; }
	if(s_depthStencil){ s_depthStencil->Release(); s_depthStencil = NULL; }
	s_depthW = s_depthH = 0;
	s_depthFmt = D3DFMT_UNKNOWN;
	s_dsFmt = D3DFMT_UNKNOWN;
	s_dsHasStencil = false;
	s_dsStencilDirty = false;
	s_clearedFrame = 0xFFFFFFFFu;
	s_constCacheValid = false;
	s_failLogged = false;	// re-arm the one-shot failure receipt per device
	s_createFailed = false;
	s_createFailFrame = 0;
	s_createFailW = s_createFailH = 0;

	// The PS is a device object: release it and reload lazily after Reset.
	if(s_prepassPS){
		((IDirect3DPixelShader9*)s_prepassPS)->Release();
		s_prepassPS = NULL;
	}
	s_prepassPSLoaded = false;

	// New device: re-arm the bounded receipt (capped per device) and report
	// the cleared depth source.
	s_receiptHave = false;
	s_receiptLines = 0;
	s_publishedNoted = false;
	s_readyNoted = false;
	QuarterDepth_Receipt(QD_EV_RELEASE, "reset");
}

// ============================================================
// QuarterDepth_DSName - printable name for the [PrepassDS] receipt
// ============================================================
static const char *QuarterDepth_DSName(D3DFORMAT fmt)
{
	switch(fmt){
	case D3DFMT_D24X8: return "D24X8";
	case D3DFMT_D32:  return "D32";
	case D3DFMT_D24S8: return "D24S8";
	case D3DFMT_D16:  return "D16";
	default:          return "unknown";
	}
}

static const char *QuarterDepth_FmtName(D3DFORMAT fmt)
{
	switch(fmt){
	case D3DFMT_R32F:      return "R32F";
	case D3DFMT_A8R8G8B8:  return "A8R8G8B8";
	default:               return "unknown";
	}
}

// ============================================================
// QuarterDepth_TargetCreate - ensure the quarter-res RT + DS pair
// ============================================================
static bool QuarterDepth_TargetCreate(int screenW, int screenH)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return false;

	int w = (screenW + 3) / 4;
	int h = (screenH + 3) / 4;
	if(w < 1) w = 1;
	if(h < 1) h = 1;

	if(s_depthTex && s_depthSurf && s_depthStencil && s_depthW == w && s_depthH == h)
		return true;

	// Creation failed earlier for this size and frame: one attempt per frame
	// (bounded), never a 6-call D3D create storm per prepass mesh.
	unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(s_createFailed && s_createFailW == w && s_createFailH == h
	   && s_createFailFrame == frame)
		return false;

	// Resolution change (or first use): drop the old pair. The alias is
	// re-published below once the new one exists.
	SSAO_PublishDepthAlias(NULL, NULL);
	if(s_depthSurf){ s_depthSurf->Release(); s_depthSurf = NULL; }
	if(s_depthTex){ s_depthTex->Release(); s_depthTex = NULL; }
	if(s_depthStencil){ s_depthStencil->Release(); s_depthStencil = NULL; }
	s_depthW = s_depthH = 0;
	s_depthFmt = D3DFMT_UNKNOWN;
	s_dsFmt = D3DFMT_UNKNOWN;
	s_dsHasStencil = false;
	s_dsStencilDirty = false;

	bool ok = false;
	HRESULT hr = E_FAIL;
	__try {
		// Colour target: R32F keeps full float depth. A8R8G8B8 is the
		// legacy-compatible fallback (8-bit depth - coarse, but valid).
		hr = dev->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F,
		                        D3DPOOL_DEFAULT, &s_depthTex, NULL);
		if(SUCCEEDED(hr)){
			s_depthFmt = D3DFMT_R32F;
		}else{
			s_depthTex = NULL;
			hr = dev->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
			                        D3DPOOL_DEFAULT, &s_depthTex, NULL);
			if(SUCCEEDED(hr))
				s_depthFmt = D3DFMT_A8R8G8B8;
		}
		if(SUCCEEDED(hr))
			hr = s_depthTex->GetSurfaceLevel(0, &s_depthSurf);
		if(SUCCEEDED(hr)){
			// DS must have the SAME size and be NON-MSAA to match the
			// non-MSAA colour RT (the game's own DS is MSAA and cannot be
			// paired with it). NOT discardable: the RT+DS pair is cleared
			// once per frame on first bind and then accumulates the nearest
			// surface across every mesh's Begin/End (each End restores the
			// game DS, so each Begin sets a different surface), and D3D9
			// makes a Discard=TRUE DS's contents invalid after
			// SetDepthStencilSurface with a different surface - which would
			// drop the accumulated depth mid-frame. Stencil bits are never
			// sampled here (and stencil state is forced off while bound), so
			// try the stencil-LESS formats first and keep D24S8/D16 only as
			// driver-compatibility fallbacks. The first accepted format is
			// reported below.
			static const D3DFORMAT dsCandidates[] = {
				D3DFMT_D24X8, D3DFMT_D32, D3DFMT_D24S8, D3DFMT_D16
			};
			const int dsCount = (int)(sizeof(dsCandidates) / sizeof(dsCandidates[0]));
			hr = E_FAIL;
			for(int i = 0; i < dsCount; i++){
				s_depthStencil = NULL;
				hr = dev->CreateDepthStencilSurface(w, h, dsCandidates[i],
				                                   D3DMULTISAMPLE_NONE, 0, FALSE,
				                                   &s_depthStencil, NULL);
				if(SUCCEEDED(hr)){
					s_dsFmt = dsCandidates[i];
					s_dsHasStencil = (dsCandidates[i] == D3DFMT_D24S8);
					s_dsStencilDirty = s_dsHasStencil;
					break;
				}
			}
		}
		ok = SUCCEEDED(hr) && s_depthTex && s_depthSurf && s_depthStencil;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		ok = false;
	}

	if(!ok){
		if(s_depthSurf){ s_depthSurf->Release(); s_depthSurf = NULL; }
		if(s_depthTex){ s_depthTex->Release(); s_depthTex = NULL; }
		if(s_depthStencil){ s_depthStencil->Release(); s_depthStencil = NULL; }
		// No partial format/stencil state may survive a failed create.
		s_depthW = s_depthH = 0;
		s_depthFmt = D3DFMT_UNKNOWN;
		s_dsFmt = D3DFMT_UNKNOWN;
		s_dsHasStencil = false;
		s_dsStencilDirty = false;
		s_createFailed = true;
		s_readyNoted = false;
		s_publishedNoted = false;
		s_createFailFrame = frame;
		s_createFailW = w;
		s_createFailH = h;
		if(!s_failLogged){
			s_failLogged = true;
			dbglog("[DepthPrepass] quarter-res depth target creation failed (hr=0x%08X) - SSAO stays off", hr);
		}
		QuarterDepth_Receipt(QD_EV_CREATE_FAIL, "rt_or_ds_create");
		return false;
	}

	s_createFailed = false;
	s_depthW = w;
	s_depthH = h;
	s_readyNoted = false;	// fresh target: report the next ready bind once
	s_clearedFrame = 0xFFFFFFFFu;	// fresh surface: clear on first bind
	QuarterDepth_PublishToSSAO();
	dbglog("[DepthPrepass] quarter-res depth %dx%d (screen %dx%d) fmt=%d",
	       w, h, screenW, screenH, (int)s_depthFmt);
	// [PrepassDS] receipt: the chosen depth-stencil format and the stencil
	// contract. Stencil-less formats have no stencil bits at all; a D24S8
	// fallback is cleared once on first bind and its stencil state is forced
	// off for the whole time it is bound (Begin sets STENCILENABLE FALSE
	// right after the bind, before any draw; End restores the saved value).
	dbglog("[PrepassDS] chosen %s (%d) stencil=%s",
	       QuarterDepth_DSName(s_dsFmt), (int)s_dsFmt,
	       s_dsHasStencil ? "present: cleared-once-on-bind, state forced off while bound"
	                      : "none (stencil-less format)");
	QuarterDepth_Receipt(QD_EV_CREATE, "ok");
	return true;
}

// ============================================================
// QuarterDepth_SetAlphaClip - latch alpha-cutout mode for next Begin
// ============================================================
void QuarterDepth_SetAlphaClip(int enabled, float ref)
{
	s_alphaClipEnabled = (enabled != 0);
	if(ref < 0.0f) ref = 0.0f;
	if(ref > 1.0f) ref = 1.0f;
	s_alphaClipRef = ref;
	// Immediate upload when device is live (supports per-mesh toggling inside an
	// active Begin/End bracket; Begin also uploads the latched value). Harmless
	// outside a bracket: c223 is used only by DepthPrepass.hlsl.
	IDirect3DDevice9 *dev = d3d9device;
	if(dev){
		float c223v[4] = { s_alphaClipEnabled ? 1.0f : 0.0f, s_alphaClipRef, 0.0f, 0.0f };
		__try { dev->SetPixelShaderConstantF(223, c223v, 1); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
}

// ============================================================
// QuarterDepth_Begin - save state, bind targets, clear once per frame
// ============================================================
// The prepass is the ONLY depth source left (depth hook removed). It feeds
// SSAO, SMAA/velocity/MB depth, and height/distance fog. Gate on actual
// consumers so heightFogEnable is not the accidental owner of the shared
// depth source (plan #2). Shipped baseline: depthPrepassEnable=0,
// heightFogEnable=1, ssaoEnable=1, smaaEnable=1 => still enabled.
static bool QuarterDepth_ConfigOn(void)
{
	return config && (config->depthPrepassEnable || config->ssaoEnable
		|| config->smaaEnable || config->velocityBufferEnable);
}

bool QuarterDepth_Begin(void)
{
	if(!QuarterDepth_ConfigOn()){
		QuarterDepth_Receipt(QD_EV_DISABLED, "config");
		return false;
	}
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev){
		QuarterDepth_Receipt(QD_EV_BIND_FAIL, "no_device");
		return false;
	}
	if(s_saved.active) return false;	// no nesting
	if(dev->TestCooperativeLevel() != D3D_OK){	// lost OR needs-reset
		QuarterDepth_Receipt(QD_EV_BIND_FAIL, "device_state");
		return false;
	}

	int scrW = 0, scrH = 0;
	if(!GetScreenSize(&scrW, &scrH)){
		QuarterDepth_Receipt(QD_EV_BIND_FAIL, "no_screensize");
		return false;
	}
	if(!QuarterDepth_TargetCreate(scrW, scrH)) return false;

	// Re-publish every frame, not only on creation: the alias can be cleared
	// externally while the target lives - a runtime depthPrepassEnable off->on
	// toggle (the owner's RefreshSSAODepthAlias drops a stale borrowed alias
	// while both prepass keys are off) or a legacy OnIntzRecreated clear
	// (never fires today). TargetCreate then
	// early-returns and the alias would stay NULL forever. Publishing is a
	// pointer compare when unchanged, so this costs nothing.
	QuarterDepth_PublishToSSAO();

	bool ok = false;
	// RT/DS refs live outside __try so an exception before ownership transfer
	// to s_saved can still release them (SEH cannot unwind C++ locals).
	IDirect3DSurface9 *rt = NULL;
	IDirect3DSurface9 *ds = NULL;
	__try {
		HRESULT hrRT = dev->GetRenderTarget(0, &rt);
		HRESULT hrDS = dev->GetDepthStencilSurface(&ds);
		// No RT / no DS bound is a legitimate device state (GetRenderTarget /
		// GetDepthStencilSurface return D3DERR_NOTFOUND with a NULL out
		// pointer): restoring NULL is exact. Only a real failure is fatal.
		const bool gotRT = SUCCEEDED(hrRT) || (hrRT == D3DERR_NOTFOUND && rt == NULL);
		const bool gotDS = SUCCEEDED(hrDS) || (hrDS == D3DERR_NOTFOUND && ds == NULL);
		if(gotRT && gotDS){
			dev->GetViewport(&s_saved.vp);
			dev->GetRenderState(D3DRS_ZENABLE, &s_saved.zEnable);
			dev->GetRenderState(D3DRS_ZWRITEENABLE, &s_saved.zWrite);
			dev->GetRenderState(D3DRS_ZFUNC, &s_saved.zFunc);
			dev->GetRenderState(D3DRS_ALPHATESTENABLE, &s_saved.alphaTest);
			dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &s_saved.alphaBlend);
			dev->GetRenderState(D3DRS_COLORWRITEENABLE, &s_saved.colorWrite);
			dev->GetRenderState(D3DRS_SRGBWRITEENABLE, &s_saved.srgbWrite);
			dev->GetRenderState(D3DRS_CULLMODE, &s_saved.cullMode);
			dev->GetRenderState(D3DRS_STENCILENABLE, &s_saved.stencil);
			dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &s_saved.scissor);
			// Transfer ownership only after every save succeeded; from here
			// on End() restores and releases, even if a later bind faults.
			s_saved.rt = rt;
			s_saved.ds = ds;
			rt = NULL;
			ds = NULL;
			s_saved.active = true;

			if(SUCCEEDED(dev->SetRenderTarget(0, s_depthSurf))
			   && SUCCEEDED(dev->SetDepthStencilSurface(s_depthStencil))){
				// Our DS is bound from here on: kill stencil state BEFORE
				// the clear and any draw. A D24S8 fallback DS must never see
				// a stencil write, and a stencil-less DS must never see
				// stencil state at all. End() restores the saved value.
				dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);

				D3DVIEWPORT9 qvp;
				qvp.X = 0;
				qvp.Y = 0;
				qvp.Width = (DWORD)s_depthW;
				qvp.Height = (DWORD)s_depthH;
				qvp.MinZ = 0.0f;
				qvp.MaxZ = 1.0f;
				dev->SetViewport(&qvp);

				// One clear per frame: colour = far (1.0 -> SSAO fail-open
				// white), depth = 1.0. Later meshes of the same frame
				// accumulate against it.
				unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
				if(frame != s_clearedFrame){
					DWORD clearFlags = D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER;
					// D24S8 fallback: the never-sampled stencil is cleared
					// once per surface (first bind after creation) so no
					// stale stencil value can survive into a bind.
					bool clearStencil = s_dsHasStencil && s_dsStencilDirty;
					if(clearStencil)
						clearFlags |= D3DCLEAR_STENCIL;
					dev->Clear(0, NULL, clearFlags, 0xFFFFFFFF, 1.0f, 0);
					// Stamp only after the clear returned: a faulted Clear
					// leaves the frame uncounted so the next mesh retries.
					s_clearedFrame = frame;
					if(clearStencil)
						s_dsStencilDirty = false;
				}

				dev->SetRenderState(D3DRS_ZENABLE, TRUE);
				dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
				dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
				dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
				dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
				dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
				dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
				dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);

				// Depth basis for DepthPrepass.hlsl (c220-c222): the same
				// A/B SSAO builds its projInfo from, plus the camera frame.
				// Saved first so End restores the registers exactly.
				s_saved.c220Saved = false;
				s_saved.c221Saved = false;
				s_saved.c222Saved = false;
				s_saved.c223Saved = false;
				s_saved.samp0Saved = false;
				RwCamera *cam = Scene.camera;
				RwFrame *camFrame = cam ? RwCameraGetFrame(cam) : NULL;
				RwMatrix *camLTM = camFrame ? RwFrameGetLTM(camFrame) : NULL;
				float n = cam ? cam->nearPlane : 0.0f;
				float f = cam ? cam->farPlane : 0.0f;
				float c0[4], c1[4], c2[4];
				// Basis is usable only when near/far are finite (far=+inf
				// makes A=inf/inf=NaN; near/far extremes can overflow B) AND
				// the derived A/B and the camera frame pos/at are finite. A
				// non-finite basis is never cached.
				bool basisOk = false;
				if(camLTM && QDFiniteFloat(n) && QDFiniteFloat(f) && n > 0.0f && f > n){
					float A = f / (f - n);
					float B = -n * f / (f - n);
					if(QDFiniteFloat(A) && QDFiniteFloat(B)
					   && QDFiniteFloat(camLTM->pos.x) && QDFiniteFloat(camLTM->pos.y)
					   && QDFiniteFloat(camLTM->pos.z)
					   && QDFiniteFloat(camLTM->at.x) && QDFiniteFloat(camLTM->at.y)
					   && QDFiniteFloat(camLTM->at.z)){
						c0[0] = A; c0[1] = B; c0[2] = 0.0f; c0[3] = 0.0f;
						c1[0] = camLTM->pos.x; c1[1] = camLTM->pos.y;
						c1[2] = camLTM->pos.z; c1[3] = 0.0f;
						c2[0] = camLTM->at.x;  c2[1] = camLTM->at.y;
						c2[2] = camLTM->at.z;  c2[3] = 0.0f;
						for(int i = 0; i < 4; i++){
							s_constCacheC0[i] = c0[i];
							s_constCacheC1[i] = c1[i];
							s_constCacheC2[i] = c2[i];
						}
						s_constCacheValid = true;
						basisOk = true;
					}
				}
				if(!basisOk){
					// Never leave last pass's c220-c222 in place: the shader
					// would reconstruct depth from the wrong camera. Reuse the
					// last valid basis if there is one; otherwise upload the
					// identity view with A=1, B=0, which makes
					// z = A + B/d = 1.0 (far plane) for every pixel so SSAO
					// fails open to white (no occlusion) instead of garbage.
					const char *reason = !camLTM ? "camLTM-null"
					                  : (!(QDFiniteFloat(n) && QDFiniteFloat(f)
					                       && n > 0.0f && f > n)
					                     ? "nearfar-invalid" : "basis-nonfinite");
					if(s_constCacheValid){
						for(int i = 0; i < 4; i++){
							c0[i] = s_constCacheC0[i];
							c1[i] = s_constCacheC1[i];
							c2[i] = s_constCacheC2[i];
						}
					}else{
						c0[0] = 1.0f; c0[1] = 0.0f; c0[2] = 0.0f; c0[3] = 0.0f;
						c1[0] = 0.0f; c1[1] = 0.0f; c1[2] = 0.0f; c1[3] = 0.0f;
						c2[0] = 0.0f; c2[1] = 0.0f; c2[2] = 1.0f; c2[3] = 0.0f;
					}
					if(dbglog_throttle("PrepassConst"))
						dbglog("[PrepassConst] fallback=1 reason=%s", reason);
				}
				// Per-register save flags: a partial save restores exactly the
				// registers actually captured (pure devices refuse all three).
				s_saved.c220Saved = SUCCEEDED(dev->GetPixelShaderConstantF(220, s_saved.c220, 1));
				s_saved.c221Saved = SUCCEEDED(dev->GetPixelShaderConstantF(221, s_saved.c221, 1));
				s_saved.c222Saved = SUCCEEDED(dev->GetPixelShaderConstantF(222, s_saved.c222, 1));
				dev->SetPixelShaderConstantF(220, c0, 1);
				dev->SetPixelShaderConstantF(221, c1, 1);
				dev->SetPixelShaderConstantF(222, c2, 1);

				// c223: alpha-cutout params for DepthPrepass.hlsl. Default disabled
				// so solid meshes are bit-identical. When enabled, the shader samples
				// s0 alpha and clips; caller must bind diffuse texture per draw.
				s_saved.c223Saved = SUCCEEDED(dev->GetPixelShaderConstantF(223, s_saved.c223, 1));
				{
					float c223v[4] = { s_alphaClipEnabled ? 1.0f : 0.0f, s_alphaClipRef, 0.0f, 0.0f };
					dev->SetPixelShaderConstantF(223, c223v, 1);
				}
				// Sampler 0 state: only save/touch when alpha-cutout is active. We set
				// LINEAR+WRAP so a bound diffuse alpha can be sampled correctly; the
				// main mesh loop rebinds texture/sampler state after the prepass bracket.
				s_saved.samp0Saved = false;
				if(s_alphaClipEnabled){
					DWORD v;
					bool sOk = true;
					sOk = sOk && SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MINFILTER, &s_saved.samp0Min));
					sOk = sOk && SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &s_saved.samp0Mag));
					sOk = sOk && SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MIPFILTER, &s_saved.samp0Mip));
					sOk = sOk && SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &s_saved.samp0AddrU));
					sOk = sOk && SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &s_saved.samp0AddrV));
					s_saved.samp0Saved = sOk;
					if(sOk){
						dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
						dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
						dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
						dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
						dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
					}
					(void)v;
				}
				ok = true;
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		ok = false;
	}

	if(!ok){
		// Refs still owned locally (a failed/partial save never bound or
		// changed device state): release so no AddRef leaks; s_saved refs
		// are released by End().
		if(rt){ rt->Release(); rt = NULL; }
		if(ds){ ds->Release(); ds = NULL; }
		// If a fault landed after the ownership transfer but before
		// s_saved.active armed, End() is a no-op: release the transferred
		// pair here so the AddRef cannot leak.
		if(!s_saved.active){
			if(s_saved.rt){ s_saved.rt->Release(); s_saved.rt = NULL; }
			if(s_saved.ds){ s_saved.ds->Release(); s_saved.ds = NULL; }
		}
		// Best-effort immediate rollback; End() stays idempotent afterwards.
		QuarterDepth_End();
		s_readyNoted = false;
		QuarterDepth_Receipt(QD_EV_BIND_FAIL, "bind");
	}else if(!s_readyNoted){
		// Once per target/device: Begin runs per prepass mesh, so an
		// unconditional READY line flooded the log (PUBLISH/READY ping-pong).
		s_readyNoted = true;
		QuarterDepth_Receipt(QD_EV_READY, "bind");
	}
	return ok;
}

// ============================================================
// QuarterDepth_End - restore exactly what Begin saved
// ============================================================
void QuarterDepth_End(void)
{
	if(!s_saved.active) return;
	IDirect3DDevice9 *dev = d3d9device;
	__try {
		if(dev){
			// Unconditional: Begin always changed RT0/DS, and a saved NULL
			// (no RT/DS was bound) must restore NULL rather than leave the
			// prepass target bound.
			dev->SetRenderTarget(0, s_saved.rt);
			dev->SetDepthStencilSurface(s_saved.ds);
			dev->SetViewport(&s_saved.vp);
			dev->SetRenderState(D3DRS_ZENABLE, s_saved.zEnable);
			dev->SetRenderState(D3DRS_ZWRITEENABLE, s_saved.zWrite);
			dev->SetRenderState(D3DRS_ZFUNC, s_saved.zFunc);
			dev->SetRenderState(D3DRS_ALPHATESTENABLE, s_saved.alphaTest);
			dev->SetRenderState(D3DRS_ALPHABLENDENABLE, s_saved.alphaBlend);
			dev->SetRenderState(D3DRS_COLORWRITEENABLE, s_saved.colorWrite);
			dev->SetRenderState(D3DRS_SRGBWRITEENABLE, s_saved.srgbWrite);
			dev->SetRenderState(D3DRS_CULLMODE, s_saved.cullMode);
			dev->SetRenderState(D3DRS_STENCILENABLE, s_saved.stencil);
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, s_saved.scissor);
			if(s_saved.c220Saved) dev->SetPixelShaderConstantF(220, s_saved.c220, 1);
			if(s_saved.c221Saved) dev->SetPixelShaderConstantF(221, s_saved.c221, 1);
			if(s_saved.c222Saved) dev->SetPixelShaderConstantF(222, s_saved.c222, 1);
			if(s_saved.c223Saved) dev->SetPixelShaderConstantF(223, s_saved.c223, 1);
			if(s_saved.samp0Saved){
				dev->SetSamplerState(0, D3DSAMP_MINFILTER, s_saved.samp0Min);
				dev->SetSamplerState(0, D3DSAMP_MAGFILTER, s_saved.samp0Mag);
				dev->SetSamplerState(0, D3DSAMP_MIPFILTER, s_saved.samp0Mip);
				dev->SetSamplerState(0, D3DSAMP_ADDRESSU, s_saved.samp0AddrU);
				dev->SetSamplerState(0, D3DSAMP_ADDRESSV, s_saved.samp0AddrV);
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
	}

	s_saved.c220Saved = false;
	s_saved.c221Saved = false;
	s_saved.c222Saved = false;
	s_saved.c223Saved = false;
	s_saved.samp0Saved = false;
	if(s_saved.rt){ s_saved.rt->Release(); s_saved.rt = NULL; }
	if(s_saved.ds){ s_saved.ds->Release(); s_saved.ds = NULL; }
	s_saved.active = false;
}
