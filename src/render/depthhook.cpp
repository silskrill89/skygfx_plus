// depthhook.cpp — INTZ depth-surface replacement for SkyGFX (rewrite 2026-12-01)
//
// PURPOSE (additive only)
//   Several postfx features (SSAO, velocity/motion blur, SMAA edge detect,
//   water parallax/refraction/caustics, height fog, underwater) need the
//   scene depth as a sampleable texture. D3D9 cannot sample a bound
//   depth-stencil surface, and StretchRect cannot convert depth formats.
//   The standard D3D9 solution (used by ReShade and ENB) is INTZ: a
//   depth-stencil texture format that is sampleable while bound.
//
// DESIGN — replace at creation, never at bind
//   The previous implementation intercepted IDirect3DDevice9::
//   SetDepthStencilSurface (vtable 39) and substituted INTZ whenever it
//   believed the game was binding its main depth surface. That approach
//   depends on seeing EVERY bind: RenderWare caches device state and may
//   call through cached pointers, so some draws wrote to the game's real
//   depth buffer while others wrote to INTZ. The two buffers diverge and
//   Z-testing becomes incoherent — see-through meshes, interiors drawn
//   over exteriors, peds clipped by stale depth.
//
//   This rewrite removes bind-time substitution completely. Instead it
//   intercepts IDirect3DDevice9::CreateDepthStencilSurface (vtable 29):
//   when the game creates a screen-sized, non-multisampled depth surface,
//   we create an INTZ texture of the same dimensions and hand THAT surface
//   to the game. The game (and RenderWare's cache) then owns exactly one
//   depth buffer for the whole device generation — the INTZ surface — so
//   every clear, test and write targets the same buffer. There is no split
//   state to get wrong, and no dependency on observing SetDS calls.
//
//   The SetDepthStencilSurface hook remains installed, but only as a
//   safety valve: it drops INTZ binds while a Suspend window is open
//   (texture/depth feedback rule) and scrubs INTZ from any sampler stage
//   before the device binds it as the DS.
//
// LIFECYCLE
//   The Reset hook is ALWAYS installed (even with depthHookEnable=0): it
//   owns the pre-Reset release of every D3DPOOL_DEFAULT resource and the
//   post-Reset recreate sequence. Without it the loading->gameplay Reset
//   fails with D3DERR_INVALIDCALL and RW's restore path NULL-derefs at
//   0x7F9A3C. INTZ itself is D3DPOOL_DEFAULT and is released through the
//   same chain (postfx OnDeviceReset -> ReleaseDefaultPoolResources ->
//   DepthHook_ReleaseResources) before the real Reset, and re-created by
//   the game's own CreateDepthStencilSurface call after it.
//
// FAILURE POLICY
//   Every step fails open: if INTZ is unsupported, creation fails, the
//   game asks for MSAA, or a surface is not screen-sized, the original
//   game surface is returned untouched. With g_intzTex == NULL every depth
//   consumer in postfx bails on its own NULL gate — no corruption, only
//   missing depth effects.
//
// INI: [SkyGFX] depthHookEnable (default 1) gates the surface hooking.
//      The Reset hook is lifecycle and always installs.

#include "depthhook.h"
#include "transparency.h"
#include "skygfx.h"
#include "../rw/gta.h" // d3d9device, Scene, RsGlobal
#include "noise.h"     // SkyNoise::ReleaseDeviceObjects / OnDeviceReset

// ============================================================
// State
// ============================================================
IDirect3DTexture9 *g_intzTex = NULL;   // our INTZ texture (sampled by postfx)
IDirect3DSurface9 *g_intzSurf = NULL;  // its level-0 surface (bound as the game's DS)

static int g_dsWidth = 0;              // INTZ dimensions (screen space)
static int g_dsHeight = 0;

static bool g_hookInstalled = false;
static bool g_depthHookOn = false;     // depthHookEnable captured at install
static bool g_intzChecked = false;     // CheckDeviceFormat attempted
static bool g_intzSupported = false;   // INTZ available on this adapter
static bool g_depthSuspended = false;  // between Suspend/Restore
static bool g_predatesHookWarned = false; // one-shot: game DS older than the hook
static DWORD g_savedZenable = TRUE;    // captured at Suspend
static DWORD g_savedZwrite = TRUE;     // captured at Suspend

// Original vtable entries
typedef HRESULT (STDMETHODCALLTYPE *ResetType)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
typedef HRESULT (STDMETHODCALLTYPE *SetDSType)(IDirect3DDevice9*, IDirect3DSurface9*);
typedef HRESULT (STDMETHODCALLTYPE *CreateDSType)(IDirect3DDevice9*, UINT, UINT, D3DFORMAT,
	D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9**, HANDLE*);
static ResetType orig_Reset = NULL;        // vtable[16]
static SetDSType orig_SetDS = NULL;        // vtable[39]
static CreateDSType orig_CreateDS = NULL;  // vtable[29]
static IDirect3DDevice9 *g_hookedDev = NULL;

// ============================================================
// Screen dimensions — trusted source
// ============================================================
// RsGlobal (0xC17040) reports the real screen size once the engine's
// raster init has run. The live camera raster can transiently point at
// the padded 2048x1024 front buffer or a reflection target, so it is only
// a pre-init fallback. Bounds reject garbage.
static bool DpGetTrustedScreenSize(int *w, int *h)
{
	if(RsGlobal){
		DWORD gw = RsGlobal->MaximumWidth;
		DWORD gh = RsGlobal->MaximumHeight;
		if(gw >= 64 && gw <= 8192 && gh >= 64 && gh <= 8192){
			*w = (int)gw;
			*h = (int)gh;
			return true;
		}
	}
	return false;
}

static void DpGetScreenSizeOrFallback(int *w, int *h)
{
	if(DpGetTrustedScreenSize(w, h))
		return;
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	*w = camRas ? camRas->width : 0;
	*h = camRas ? camRas->height : 0;
}

// ============================================================
// SSAO depth alias (postfx_ssao.cpp owns the raw alias pair)
// ============================================================
// postfx_ssao.cpp points g_ssaoDepthTex / g_ssaoDepthSurf at our texture
// without holding a reference. Whenever we free or replace INTZ we must
// drop the alias first (compare-then-NULL); when INTZ becomes valid again
// we heal it ONLY from NULL (never overwrite a foreign texture postfx
// owns outright).
static void DpInvalidateSsaoDepthAlias(void)
{
	extern IDirect3DTexture9 *g_ssaoDepthTex;
	extern IDirect3DSurface9 *g_ssaoDepthSurf;
	if(g_ssaoDepthTex == g_intzTex) g_ssaoDepthTex = NULL;
	if(g_ssaoDepthSurf == g_intzSurf) g_ssaoDepthSurf = NULL;
}

static void DpRebindSsaoDepthAlias(void)
{
	extern IDirect3DTexture9 *g_ssaoDepthTex;
	extern IDirect3DSurface9 *g_ssaoDepthSurf;
	if(!g_intzTex || !g_intzSurf) return;
	if(g_ssaoDepthTex) return; // foreign or already aliased — leave it alone
	g_ssaoDepthTex  = g_intzTex;
	g_ssaoDepthSurf = g_intzSurf;
	if(dbglog_once("intz_rebind"))
		dbglog("[DepthHook] alias rebound g_ssaoDepthTex=%p surf=%p <- INTZ=%p",
		       (void*)g_ssaoDepthTex, (void*)g_ssaoDepthSurf, (void*)g_intzTex);
}

// ============================================================
// INTZ sampler scrub
// ============================================================
// A surface must never be bound as a shader resource and as the
// depth-stencil at the same time (D3D9/INTZ feedback rule). Consumers
// unbind INTZ before calling Restore; this net catches anything missed.
static void DpUnbindIntzFromSamplers(IDirect3DDevice9 *dev)
{
	if(!dev || !g_intzTex) return;
	for(DWORD s = 0; s < 8; s++){
		IDirect3DBaseTexture9 *tex = NULL;
		if(FAILED(dev->GetTexture(s, &tex)) || !tex)
			continue;
		if(tex == (IDirect3DBaseTexture9*)g_intzTex){
			dev->SetTexture(s, NULL);
			if(dbglog_throttle("intz_scrub"))
				dbglog("DepthHook: INTZ was bound on sampler %u while becoming the DS — unbound", (unsigned)s);
		}
		tex->Release();
	}
}

// ============================================================
// INTZ resource management
// ============================================================
static void DpDestroyIntz(const char *why)
{
	DpInvalidateSsaoDepthAlias();
	if(g_intzSurf){ g_intzSurf->Release(); g_intzSurf = NULL; }
	if(g_intzTex){ g_intzTex->Release(); g_intzTex = NULL; }
	g_dsWidth = 0;
	g_dsHeight = 0;
	if(why)
		dbglog("[DepthHook] INTZ released (%s)", why);
}

// Create INTZ at the given size. On success this becomes the current INTZ;
// on failure the previous state is untouched.
static bool DpCreateIntz(IDirect3DDevice9 *dev, int w, int h)
{
	if(!dev || w < 64 || h < 64) return false;

	IDirect3DTexture9 *tex = NULL;
	HRESULT hr = dev->CreateTexture(w, h, 1, D3DUSAGE_DEPTHSTENCIL,
		(D3DFORMAT)MAKEFOURCC('I','N','T','Z'), D3DPOOL_DEFAULT, &tex, NULL);
	if(FAILED(hr) || !tex){
		if(dbglog_once("intz_create_fail"))
			dbglog("[DepthHook] CreateTexture INTZ %dx%d failed hr=0x%08X — depth features off", w, h, (unsigned)hr);
		return false;
	}
	IDirect3DSurface9 *surf = NULL;
	hr = tex->GetSurfaceLevel(0, &surf);
	if(FAILED(hr) || !surf){
		dbglog("[DepthHook] GetSurfaceLevel INTZ failed hr=0x%08X", (unsigned)hr);
		tex->Release();
		return false;
	}

	// Success: swap in the new resources.
	DpDestroyIntz(NULL);
	g_intzTex  = tex;
	g_intzSurf = surf;
	g_dsWidth  = w;
	g_dsHeight = h;
	DpRebindSsaoDepthAlias();

	if(dbglog_once("intz_created") || dbglog_throttle("intz_created_t"))
		dbglog("[DepthHook] INTZ %dx%d tex=%p surf=%p (game depth surface replaced)",
		       w, h, (void*)g_intzTex, (void*)g_intzSurf);
	return true;
}

// ============================================================
// Hook: CreateDepthStencilSurface (vtable 29) — the replacement point
// ============================================================
static HRESULT STDMETHODCALLTYPE hook_CreateDS(IDirect3DDevice9 *dev,
	UINT Width, UINT Height, D3DFORMAT Format,
	D3DMULTISAMPLE_TYPE MultiSample, DWORD MultisampleQuality, BOOL Discard,
	IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle)
{
	HRESULT hr = orig_CreateDS(dev, Width, Height, Format,
		MultiSample, MultisampleQuality, Discard, ppSurface, pSharedHandle);
	if(FAILED(hr) || !ppSurface || !*ppSurface)
		return hr; // let the game see its own failure

	// Fail open: only screen-sized, single-sampled, private depth surfaces
	// are replaced. Reflection cameras, env maps, MSAA and shared surfaces
	// keep the game's original surface untouched.
	bool replace = g_depthHookOn && g_intzSupported && !pSharedHandle &&
		MultiSample == D3DMULTISAMPLE_NONE;
	if(replace){
		int sw = 0, sh = 0;
		DpGetScreenSizeOrFallback(&sw, &sh);
		if(sw < 64 || sh < 64){
			// Screen not known yet: accept the requested size as the screen
			// size if it looks sane (first DS is created at screen dims).
			if((int)Width >= 64 && (int)Height >= 64){ sw = (int)Width; sh = (int)Height; }
		}
		replace = (sw >= 64 && sh >= 64 &&
		           (int)Width == sw && (int)Height == sh);
	}

	static int dbgCreateDSCalls = 0;
	if(dbgCreateDSCalls < 4){
		dbgCreateDSCalls++;
		int dsw = 0, dsh = 0;
		DpGetScreenSizeOrFallback(&dsw, &dsh);
		dbglog("[DepthHook] CreateDS %ux%u fmt=%d ms=%d msq=%u discard=%d shared=%p screen=%dx%d on=%d sup=%d -> replace=%d",
		       Width, Height, (int)Format, (int)MultiSample, MultisampleQuality, (int)Discard,
		       (void*)pSharedHandle, dsw, dsh, (int)g_depthHookOn, (int)g_intzSupported, (int)replace);
	}

	if(replace && DpCreateIntz(dev, (int)Width, (int)Height)){
		// Hand the game the INTZ surface instead of the one it created.
		IDirect3DSurface9 *gameSurf = *ppSurface;
		*ppSurface = g_intzSurf;
		gameSurf->Release();
		return D3D_OK;
	}

	return hr;
}

// ============================================================
// Hook: SetDepthStencilSurface (vtable 39) — safety valve only
// ============================================================
// No substitution happens here. The game binds the surface it owns (which
// IS our INTZ after replacement). We only:
//   1. drop INTZ binds while a Suspend window is open (feedback rule), and
//   2. scrub INTZ from sampler stages before it becomes the DS.
static HRESULT STDMETHODCALLTYPE hook_SetDS(IDirect3DDevice9 *dev, IDirect3DSurface9 *pDS)
{
	if(!pDS)
		return orig_SetDS(dev, NULL);

	if(g_depthSuspended){
		// The postfx window owns the device depth state right now. Binding
		// INTZ during sampling would be a feedback loop; a foreign surface
		// bind is passed through raw for the duration of the pass.
		if(pDS == g_intzSurf)
			return orig_SetDS(dev, NULL);
		return orig_SetDS(dev, pDS);
	}

	if(pDS == g_intzSurf)
		DpUnbindIntzFromSamplers(dev);

	static bool dsForeignLogged = false;
	if(g_depthHookOn && pDS != g_intzSurf && !g_intzSurf && !dsForeignLogged){
		D3DSURFACE_DESC fd;
		int fsw = 0, fsh = 0;
		DpGetScreenSizeOrFallback(&fsw, &fsh);
		if(SUCCEEDED(pDS->GetDesc(&fd))){
			dsForeignLogged = true;
			dbglog("[DepthHook] foreign DS bound %ux%u fmt=%u ms=%u intz=NULL screen=%dx%d — CreateDS replacement never fired",
			       (unsigned)fd.Width, (unsigned)fd.Height, (unsigned)fd.Format,
			       (unsigned)fd.MultiSampleType, fsw, fsh);
		}
	}

	if(g_depthHookOn && g_intzSupported && pDS != g_intzSurf){
		D3DSURFACE_DESC ld;
		if(SUCCEEDED(pDS->GetDesc(&ld)) && ld.MultiSampleType == D3DMULTISAMPLE_NONE){
			int lsw = 0, lsh = 0;
			DpGetScreenSizeOrFallback(&lsw, &lsh);
			if(lsw >= 64 && lsh >= 64 &&
			   (int)ld.Width == lsw && (int)ld.Height == lsh){
				if(!(g_intzSurf && g_dsWidth == (int)ld.Width && g_dsHeight == (int)ld.Height)){
					if(DpCreateIntz(dev, (int)ld.Width, (int)ld.Height) &&
					   !g_predatesHookWarned){
						g_predatesHookWarned = true;
						dbglog("[DepthHook] predated game depth surface %ux%u replaced live with INTZ",
						       (unsigned)ld.Width, (unsigned)ld.Height);
					}
				}
				if(g_intzSurf && g_dsWidth == (int)ld.Width && g_dsHeight == (int)ld.Height){
					DpUnbindIntzFromSamplers(dev);
					return orig_SetDS(dev, g_intzSurf);
				}
			}
		}
	}

	// One-shot diagnostic: a screen-sized, non-INTZ depth surface means the
	// game created its depth buffer before this hook was installed (the
	// first device generation). It will be transparently replaced on the
	// next ActivateDevice Reset; until then depth consumers stay NULL-gated.
	if(g_depthHookOn && g_intzSupported && g_intzSurf && pDS != g_intzSurf &&
	   !g_predatesHookWarned){
		D3DSURFACE_DESC d;
		int sw = 0, sh = 0;
		DpGetScreenSizeOrFallback(&sw, &sh);
		if(SUCCEEDED(pDS->GetDesc(&d)) && sw >= 64 &&
		   (int)d.Width == sw && (int)d.Height == sh){
			g_predatesHookWarned = true;
			dbglog("[DepthHook] game depth surface predates the hook (%dx%d) — depth features idle until next device Reset",
			       (int)d.Width, (int)d.Height);
		}
	}

	return orig_SetDS(dev, pDS);
}

// ============================================================
// Hook: Reset (vtable 16) — lifecycle owner, always installed
// ============================================================
extern void ReleaseDefaultPoolResources(void);
extern void OnDeviceReset(void);           // postfx.cpp global reset chain
extern void Pipeline_InvalidateShaders(void);
extern void UI_ImGuiInvalidateDeviceObjects(void);
extern void UI_ImGuiCreateDeviceObjects(void);

static HRESULT STDMETHODCALLTYPE hook_Reset(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *pParams)
{
	// Pre-Reset: release every D3DPOOL_DEFAULT resource. D3D9 requires all
	// DEFAULT-pool resources to be gone before Reset; a missed one fails the
	// Reset with D3DERR_INVALIDCALL, after which RW's restore path
	// NULL-derefs (0x7F9A3C). postfx's OnDeviceReset covers its own pool
	// plus our INTZ (ReleaseDefaultPoolResources -> DepthHook_ReleaseResources).
	OnDeviceReset();

	// INTZ bookkeeping (the resources themselves are already released above).
	g_depthSuspended = false;
	g_predatesHookWarned = false;

	// ImGui device objects (D3DPOOL_DEFAULT) — release before the real Reset.
	UI_ImGuiInvalidateDeviceObjects();

	// SkyNoise tile is D3DPOOL_DEFAULT — release before Reset, stats cleared
	// by SkyNoise::OnDeviceReset below.
	SkyNoise::ReleaseDeviceObjects();

	// Water pipe RTs (D3DPOOL_DEFAULT) — release before Reset, lazily rebuilt.
	extern void WaterPipe_ReleaseDeviceObjects(void);
	WaterPipe_ReleaseDeviceObjects();

	HRESULT hr = orig_Reset(dev, pParams);
	if(FAILED(hr))
		dbglog("DepthHook: orig_Reset FAILED hr=0x%08X - RW restore path will run on a lost device", (unsigned)hr);

	if(SUCCEEDED(hr)){
		// Shaders dead-handled by Reset: invalidate and rebuild so RW's
		// value-compare caches don't skip over dead handles.
		Pipeline_InvalidateShaders();
		CreateShaders();

		// Lazy shader-latch resetters not covered by CreateShaders.
		extern void FxResetShaderLatches(void);
		extern void UWResetShaderLatches(void);
		extern void GrassResetShaderLatches(void);
		extern void BuildingResetShaderLatches(void);
		extern void MirrorResetShaderLatches(void);
		FxResetShaderLatches();
		UWResetShaderLatches();
		GrassResetShaderLatches();
		BuildingResetShaderLatches();
		MirrorResetShaderLatches();

		// Canonical frame-boundary state for the new device generation.
		extern void pipeApplyWorldBaseline(const char *tag);
		if(!config || config->stateBaselineEnable)
			pipeApplyWorldBaseline("DeviceReset");

		// Close the corona window: no sprite state may survive a Reset.
		extern void CoronaWindow_Close(void);
		CoronaWindow_Close();

		// Texture-alpha classifier cache: re-classify on the new device.
		extern void TexAlpha_OnDeviceReset(void);
		TexAlpha_OnDeviceReset();

		// Noise tile bookkeeping (CPU tile kept, texture lazily recreated).
		SkyNoise::OnDeviceReset();

		// IVGrade's raw CreatePixelShader handle.
		extern void PostFX_IVGradeInvalidateShader(void);
		PostFX_IVGradeInvalidateShader();

		// ImGui device objects for the new device generation.
		UI_ImGuiCreateDeviceObjects();

		// RW's last-shader bookkeeping names dead handles after Reset; seed
		// both to none so the next set is a real transition, not a skip.
		*(void**)0x8E2448 = NULL;	// _rwD3D9LastVertexShaderUsed
		*(void**)0x8E244C = NULL;	// _rwD3D9LastPixelShaderUsed

		// Z back to the device default on all three layers so the caches
		// agree with the fresh device.
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
		RwD3D9SetRenderState(D3DRS_ZENABLE, TRUE);
		dev->SetRenderState(D3DRS_ZENABLE, TRUE);
	}

	// INTZ re-creates through the game's own CreateDepthStencilSurface call
	// after Reset (hook_CreateDS). Until then g_intzTex stays NULL and every
	// depth consumer NULL-gates.
	return hr;
}

// ============================================================
// Public API
// ============================================================
void DepthHook_Install(IDirect3DDevice9 *dev)
{
	DBGLOG_ENTER("DepthHook_Install");
	if(g_hookInstalled) return;
	if(!dev) return;

	g_depthHookOn = (config && config->depthHookEnable);
	if(!g_depthHookOn)
		dbglog("DepthHook: depth-surface hooking disabled by config (depthHookEnable=0) - Reset hook still installed");

	// WndProc guard: installed here (device creation = window exists, before
	// frame #1) so the vanilla WM_ACTIVATEAPP media-control race at the
	// logo/intro is guarded from the first message.
	extern void UI_InstallWndProcGuard(IDirect3DDevice9 *device);
	UI_InstallWndProcGuard(dev);

	void **vtable = *(void***)dev;
	orig_Reset = (ResetType)vtable[16];
	orig_SetDS = (SetDSType)vtable[39];
	orig_CreateDS = (CreateDSType)vtable[29];

	DWORD oldProtect = 0;

	// Reset hook: ALWAYS (lifecycle owner).
	VirtualProtect(&vtable[16], sizeof(void*), PAGE_READWRITE, &oldProtect);
	vtable[16] = (void*)hook_Reset;
	VirtualProtect(&vtable[16], sizeof(void*), oldProtect, &oldProtect);

	if(g_depthHookOn){
		// Query INTZ support once (no resources created here — INTZ is only
		// created when the game creates a screen-sized depth surface, so the
		// dimensions are always the game's own).
		if(!g_intzChecked){
			g_intzChecked = true;
			IDirect3D9 *d3d = NULL;
			if(SUCCEEDED(dev->GetDirect3D(&d3d)) && d3d){
				g_intzSupported = SUCCEEDED(d3d->CheckDeviceFormat(
					D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
					D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE,
					(D3DFORMAT)MAKEFOURCC('I','N','T','Z')));
				d3d->Release();
			}
			if(!g_intzSupported)
				dbglog("DepthHook: INTZ not supported by this adapter — depth features off (pass-through)");
		}

		// CreateDepthStencilSurface: the replacement point.
		VirtualProtect(&vtable[29], sizeof(void*), PAGE_READWRITE, &oldProtect);
		vtable[29] = (void*)hook_CreateDS;
		VirtualProtect(&vtable[29], sizeof(void*), oldProtect, &oldProtect);

		// SetDepthStencilSurface: safety valve (suspend guard + sampler scrub).
		VirtualProtect(&vtable[39], sizeof(void*), PAGE_READWRITE, &oldProtect);
		vtable[39] = (void*)hook_SetDS;
		VirtualProtect(&vtable[39], sizeof(void*), oldProtect, &oldProtect);
	}

	g_hookedDev = dev;
	g_hookInstalled = true;

	diag_registerScope("DepthHook_Install", (void*)DepthHook_Install);
	diag_registerScope("DepthHook_Suspend", (void*)DepthHook_Suspend);
	diag_registerScope("DepthHook_Restore", (void*)DepthHook_Restore);
	diag_registerScope("DepthHook_ReleaseResources", (void*)DepthHook_ReleaseResources);

	dbglog("DepthHook: installed (resetHook=always, depthHook=%s, INTZ=%s)",
	       g_depthHookOn ? "on" : "off", g_intzSupported ? "yes" : "no");
}

// ============================================================
// Depth-dim assertion (depth UV-stretch guard)
// ============================================================
// INTZ is created at the screen dims. Depth consumers draw a screen-space
// quad sized to the live camera raster; if that disagrees with INTZ the
// depth taps stretch silently. Cheap no-op when dims agree.
void DepthHook_AssertDepthDims(const char *site)
{
	if(!g_intzSurf) return;
	D3DSURFACE_DESC izd;
	if(FAILED(g_intzSurf->GetDesc(&izd))) return;
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!camRas) return;
	if(camRas->width == (int)izd.Width && camRas->height == (int)izd.Height)
		return;
	if(dbglog_throttle("depthdim"))
		dbglog("[depthdim] %s: camRas=%dx%d != INTZ=%dx%d (depth UV stretch risk)",
			site ? site : "?", camRas->width, camRas->height,
			(int)izd.Width, (int)izd.Height);
}

// ============================================================
// Frame-start depth clear
// ============================================================
// The game's own clear targets whatever DS is bound; after replacement that
// is INTZ, so this is belt-and-braces for paths that skip the clear. Runs
// before any postfx sampling, so no Suspend window is needed.
void DepthHook_ClearDepth(void)
{
	if(!g_hookInstalled) return;

	// One-shot diagnosis: if the hook is on, INTZ is supported, and many
	// frames pass without any INTZ, the game's depth surface was created
	// before our CreateDepthStencilSurface hook (and was never recreated by
	// a device Reset). Depth features stay idle and fail open; this receipt
	// makes that visible instead of silent.
	if(g_depthHookOn && g_intzSupported && !g_intzSurf){
		static int s_clearFrames = 0;
		if(++s_clearFrames == 600 && dbglog_once("intz_absent"))
			dbglog("[DepthHook] INTZ absent after %d frames — game depth surface predates the hook or CreateDS was bypassed",
			       s_clearFrames);
		return;
	}
	if(!g_intzSurf) return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;

	IDirect3DSurface9 *prevDS = NULL;
	dev->GetDepthStencilSurface(&prevDS);
	if(prevDS != g_intzSurf)
		orig_SetDS(dev, g_intzSurf);
	D3DRECT rect = { 0, 0, (LONG)g_dsWidth, (LONG)g_dsHeight };
	dev->Clear(1, &rect, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
	if(prevDS && prevDS != g_intzSurf)
		orig_SetDS(dev, prevDS);
	if(prevDS) prevDS->Release();

	if(dbglog_once("depth_clear"))
		dbglog("[DepthHook] clear INTZ depth %dx%d at frame start", g_dsWidth, g_dsHeight);
}

// ============================================================
// Suspend / Restore — sampling windows
// ============================================================
void DepthHook_Suspend(void)
{
	if(!g_hookInstalled || !g_intzSurf) return;
	if(g_depthSuspended){
		dbglog("DepthHook: WARNING unbalanced Suspend (already suspended)");
		return;
	}
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;

	DepthHook_AssertDepthDims("suspend");

	dev->GetRenderState(D3DRS_ZENABLE, &g_savedZenable);
	dev->GetRenderState(D3DRS_ZWRITEENABLE, &g_savedZwrite);

	orig_SetDS(dev, NULL);
	Transparency_SetZEnabled(false); // all three layers
	g_depthSuspended = true;
}

void DepthHook_Restore(void)
{
	// Close the window unconditionally: a lost/released device mid-window
	// must not leave ZENABLE=false or a stale suspend flag behind.
	if(!g_depthSuspended){
		if(g_hookInstalled && g_intzSurf)
			dbglog("DepthHook: WARNING unbalanced Restore (not suspended)");
		return;
	}
	IDirect3DDevice9 *dev = d3d9device;
	g_depthSuspended = false;
	if(!dev) return;

	// Restore the exact pre-Suspend Z state on all three layers.
	Transparency_SetZEnabled(g_savedZenable ? true : false);
	Transparency_SetZWrite(g_savedZwrite ? true : false);

	// Re-bind the depth surface the game owns. With replacement that is our
	// INTZ; if INTZ was released mid-window (device lost) there is nothing
	// valid to bind and the next game SetDS supplies the surface.
	if(g_intzSurf){
		DpUnbindIntzFromSamplers(dev);
		orig_SetDS(dev, g_intzSurf);
		if(dbglog_throttle("restore_intz")){
			IDirect3DSurface9 *now = NULL;
			dev->GetDepthStencilSurface(&now);
			bool onIntz = (now == g_intzSurf);
			if(now) now->Release();
			dbglog("[DepthHook] restore re-bound INTZ (deviceDS_is_intz=%d)", onIntz ? 1 : 0);
		}
	}
}

// ============================================================
// Release (device reset / shutdown / pool loss)
// ============================================================
void DepthHook_ReleaseResources(void)
{
	DBGLOG_ENTER("DepthHook_ReleaseResources");
	// If a suspend window is open, close it first so ZENABLE cannot be left
	// false with no INTZ to re-bind.
	if(g_depthSuspended){
		IDirect3DDevice9 *dev = d3d9device;
		g_depthSuspended = false;
		if(dev)
			Transparency_SetZEnabled(g_savedZenable ? true : false);
	}
	// The INTZ may be the game's currently bound depth-stencil surface. A
	// bound D3DPOOL_DEFAULT surface cannot be released, which makes Reset
	// fail and RW's restore path NULL-deref at 0x7F9A3C (New Game crash).
	// Unbind the DS and scrub INTZ from the sampler stages first.
	if(d3d9device && g_intzSurf){
		IDirect3DSurface9 *curDS = NULL;
		if(SUCCEEDED(d3d9device->GetDepthStencilSurface(&curDS))){
			if(curDS == g_intzSurf)
				d3d9device->SetDepthStencilSurface(NULL);
			curDS->Release();
		}
		DpUnbindIntzFromSamplers(d3d9device);
	}
	DpDestroyIntz("release");
}

// ============================================================
// MSAA depth resolve (2026-12-05)
// ============================================================
// D3D9 cannot sample a multisampled depth-stencil surface and the game runs
// its scene into a 4x MSAA DS, so the CreateDS interception never fires.
// StretchRect depth resolve is only documented for matching formats, but some
// drivers accept MSAA D24S8 -> INTZ. Try it; on success the normal depth
// consumers (water refraction validity, sceneZ, height fog, SSAO) come alive
// with no extra geometry submission.
IDirect3DTexture9 *
DepthHook_ResolveMsaaDepth(void)
{
	if(!d3d9device)
		return NULL;
	IDirect3DSurface9 *ds = NULL;
	if(FAILED(d3d9device->GetDepthStencilSurface(&ds)) || !ds)
		return NULL;
	D3DSURFACE_DESC dd;
	if(FAILED(ds->GetDesc(&dd))){
		ds->Release();
		return NULL;
	}
	if(dd.MultiSampleType == D3DMULTISAMPLE_NONE){
		ds->Release();
		return NULL;	// CreateDS INTZ path owns the single-sample case
	}
	// Once the driver rejects the resolve, retrying every water draw would
	// create/destroy an INTZ each frame; latch the rejection for the session.
	static bool s_msaaResolveRejected = false;
	if(s_msaaResolveRejected){
		ds->Release();
		return NULL;
	}
	bool createdHere = false;
	if(!g_intzTex || !g_intzSurf ||
	   g_dsWidth != (int)dd.Width || g_dsHeight != (int)dd.Height){
		IDirect3DTexture9 *tex = NULL;
		HRESULT chr = d3d9device->CreateTexture(dd.Width, dd.Height, 1,
			D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I','N','T','Z'),
			D3DPOOL_DEFAULT, &tex, NULL);
		if(FAILED(chr) || !tex){
			static bool loggedCreateFail = false;
			if(!loggedCreateFail){
				loggedCreateFail = true;
				dbglog("[DepthHook] MSAA resolve CreateTexture INTZ %dx%d failed hr=0x%08X - depth features off",
				       (int)dd.Width, (int)dd.Height, (unsigned)chr);
			}
			ds->Release();
			return NULL;
		}
		IDirect3DSurface9 *surf = NULL;
		if(FAILED(tex->GetSurfaceLevel(0, &surf)) || !surf){
			tex->Release();
			ds->Release();
			return NULL;
		}
		DpDestroyIntz("msaa-resize");
		g_intzTex = tex;
		g_intzSurf = surf;
		g_dsWidth = (int)dd.Width;
		g_dsHeight = (int)dd.Height;
		DpRebindSsaoDepthAlias();
		createdHere = true;
		dbglog("[DepthHook] MSAA resolve INTZ %dx%d tex=%p surf=%p (trying StretchRect)",
		       g_dsWidth, g_dsHeight, (void*)g_intzTex, (void*)g_intzSurf);
	}
	HRESULT hr = d3d9device->StretchRect(ds, NULL, g_intzSurf, NULL, D3DTEXF_POINT);
	if(hr == D3DERR_INVALIDCALL){
		// The source may not be readable while bound as the DS: unbind,
		// retry, and restore the exact surface (net-zero for the cache).
		IDirect3DSurface9 *cur = NULL;
		if(SUCCEEDED(d3d9device->GetDepthStencilSurface(&cur))){
			d3d9device->SetDepthStencilSurface(NULL);
			hr = d3d9device->StretchRect(ds, NULL, g_intzSurf, NULL, D3DTEXF_POINT);
			d3d9device->SetDepthStencilSurface(cur);
			cur->Release();
		}
	}
	ds->Release();
	if(SUCCEEDED(hr)){
		static bool loggedOk = false;
		if(!loggedOk){
			loggedOk = true;
			dbglog("[DepthHook] MSAA depth resolve OK %dx%d ms=%d -> INTZ (sampleable depth live)",
			       g_dsWidth, g_dsHeight, (int)dd.MultiSampleType);
		}
		return g_intzTex;
	}
	static bool loggedFail = false;
	if(!loggedFail){
		loggedFail = true;
		dbglog("[DepthHook] MSAA depth resolve FAILED hr=0x%08X (%dx%d ms=%d) - driver rejects depth->INTZ; prepass needed",
		       (unsigned)hr, (int)dd.Width, (int)dd.Height, (int)dd.MultiSampleType);
	}
	// A failed resolve must not leave an uninitialised INTZ behind: the other
	// depth consumers gate on g_intzTex != NULL and would sample garbage.
	if(createdHere)
		DpDestroyIntz("msaa-fail");
	s_msaaResolveRejected = true;
	return NULL;
}
