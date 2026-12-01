// depthhook.cpp — INTZ direct-binding depth hook for DXVK compatibility
//
// Hooks IDirect3DDevice9::SetDepthStencilSurface (vtable index 39) and
// IDirect3DDevice9::Reset (vtable index 16) to substitute an INTZ texture
// as the scene depth-stencil. INTZ is sampleable as a shader resource
// while simultaneously bound as the depth-stencil, eliminating all
// StretchRect depth copies that DXVK blocks.
//
// INI kill-switch: [SkyGFX] depthHookEnable=0 (default 0) — gates ONLY the
// depth-surface hooking (SetDepthStencilSurface + INTZ substitution). The
// Reset hook is ALWAYS installed: it owns the pre-Reset D3DPOOL_DEFAULT
// release sequence and the post-Reset recreate sequence, without which the
// loading->gameplay Reset fails D3DERR_INVALIDCALL and RW's restore path
// crashes at 0x7F9A3C (startup device-Reset crash fix, 2026-10-31).
//
// If INTZ is unsupported by the GPU, the hook logs once and passes
// through — SSAO/velocity/fog consumers bail on NULL g_intzTex.

#include "depthhook.h"
#include "transparency.h"
#include "skygfx.h"
#include "../rw/gta.h" // for d3d9device, Scene
#include "noise.h"     // SkyNoise::ReleaseDeviceObjects / OnDeviceReset

// ============================================================
// INTZ resources
// ============================================================
IDirect3DTexture9 *g_intzTex = NULL;
IDirect3DSurface9 *g_intzSurf = NULL;

// The game's real depth-stencil surface (cached on first substitute)
static IDirect3DSurface9 *g_gameDS = NULL;

// Device dimensions (from camera raster, not pRasterFrontBuffer)
static int g_dsWidth = 0;
static int g_dsHeight = 0;

// Hook state
static bool g_hookInstalled = false;
static bool g_intzSupported = false;   // true after successful CheckDeviceFormat
static bool g_intzChecked = false;     // true after CheckDeviceFormat attempted
static bool g_depthSuspended = false;  // true between Suspend/Restore
static DWORD g_savedZenable = TRUE;    // ZENABLE state saved in Suspend, restored in Restore
static DWORD g_savedZwrite = TRUE;    // ZWRITE state saved in Suspend, restored in Restore

// First-frame stability: defer INTZ substitution until cam dims stabilize
static int s_lastDsW = 0;
static int s_lastDsH = 0;
static int s_dsStableCount = 0;

// Original vtable function pointers
typedef HRESULT (STDMETHODCALLTYPE *SetDSType)(IDirect3DDevice9*, IDirect3DSurface9*);
typedef HRESULT (STDMETHODCALLTYPE *ResetType)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
static SetDSType orig_SetDS = NULL;
static ResetType orig_Reset = NULL;
static IDirect3DDevice9 *g_hookedDev = NULL;

// ============================================================
// INTZ creation
// ============================================================
static bool CreateINTZResources(IDirect3DDevice9 *dev, int w, int h) {
	// Release old first
	DepthHook_ReleaseResources();

	g_dsWidth = w;
	g_dsHeight = h;

	IDirect3D9 *d3d = NULL;
	if(FAILED(dev->GetDirect3D(&d3d)) || !d3d)
		return false;

	HRESULT hr = d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
		D3DFMT_X8R8G8B8, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE,
		(D3DFORMAT)MAKEFOURCC('I','N','T','Z'));

	g_intzChecked = true;
	g_intzSupported = SUCCEEDED(hr);
	d3d->Release();

	if(!g_intzSupported) {
		dbglog("DepthHook: INTZ not supported, hook disabled");
		return false;
	}

	// Defer texture creation until plausible dims are known (RsGlobal
	// populated / camera raster valid). g_intzSupported stays true so the
	// lazy recreate in hook_SetDS can create it on a later frame. An INTZ
	// created at an implausible size would fail SetDS on every normal frame
	// (D3D9 rejects a DS smaller than the RT).
	if(w < 64 || h < 64) {
		dbglog("DepthHook: INTZ supported, deferring creation (dims %dx%d not valid yet)", w, h);
		return false;
	}

	hr = dev->CreateTexture(w, h, 1, D3DUSAGE_DEPTHSTENCIL,
		(D3DFORMAT)MAKEFOURCC('I','N','T','Z'),
		D3DPOOL_DEFAULT, &g_intzTex, NULL);
	if(FAILED(hr)) {
		dbglog("DepthHook: CreateTexture INTZ failed hr=0x%08X", hr);
		return false;
	}

	g_intzTex->GetSurfaceLevel(0, &g_intzSurf);
	dbglog("DepthHook: Create INTZ tex=%p surf=%p %dx%d pool=DEFAULT usage=DEPTHSTENCIL format=INTZ",
		g_intzTex, g_intzSurf, w, h);
	return true;
}

// DepthHook scope tags (registered in Install)

// ============================================================
// Trusted screen dims (same doctrine as forwardplus.cpp's
// FpGetTrustedScreenSize)
// ============================================================
// RsGlobal is a fixed exe address (0xC17040) that is zero until the game's
// Rs init runs, and during the geometry-phase camera-raster swap the LIVE
// raster reports the transient 2048x1024 IBL/classify size. Matching the
// depth-stencil against the live raster during a swap frame caches the swap
// raster's DS as g_gameDS and substitutes an INTZ of the wrong size — the
// substitution SetDS then fails (D3D9 rejects a DS smaller than the render
// target) and Restore's rebind of the poisoned g_gameDS fails the same way,
// leaving DS=NULL with ZENABLE=TRUE: every draw fails and the world goes
// blank. Bounds [64, 8192] reject that.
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

// ============================================================
// INTZ sampler scrub
// ============================================================
// NVIDIA's INTZ constraint (and D3D9's texture/depth-stencil feedback rule in
// general): a surface must never be bound as a texture on a sampler AND as the
// depth-stencil at the same time — the next draw is a feedback loop and is
// rejected/undefined (draw dropped or coloured garbage).
//
// The six postfx passes that bind g_ssaoDepthTex (which IS g_intzTex) on a
// sampler — postfx.cpp CopyDepthToPrev (s0), DrawNormalBufferToTexture (s0),
// DrawPipeChain (s2), DrawSMAA_EdgeDetect (s2), DrawVelocityBuffer (s0),
// DrawMotionBlur (s2) — now unbind it themselves before handing control
// back to DepthHook_Restore. DpUnbindIntzFromSamplers below is therefore a
// SAFETY NET, not the primary mechanism: it catches any missed or future
// path that still holds INTZ when it becomes the device DS — either from
// hook_SetDS's substitution on the next screen SetDepthStencilSurface or
// from Restore's INTZ fallback paths — where any stage still holding it
// turns the following draws into a feedback loop.
static void DpUnbindIntzFromSamplers(IDirect3DDevice9 *dev)
{
	if(!dev || !g_intzTex) return;
	for(DWORD s = 0; s < 8; s++) {
		IDirect3DBaseTexture9 *tex = NULL;
		if(FAILED(dev->GetTexture(s, &tex)) || !tex)
			continue;
		if(tex == (IDirect3DBaseTexture9*)g_intzTex) {
			dev->SetTexture(s, NULL);
			if(dbglog_throttle("intz_scrub"))
				dbglog("DepthHook: INTZ still bound on sampler %u while it becomes the DS — unbound", (unsigned)s);
		}
		tex->Release();
	}
}

// ============================================================
// SSAO depth-alias invalidation (the freeer's half of the contract)
// ============================================================
// postfx_ssao.cpp owns the raw alias pair g_ssaoDepthTex / g_ssaoDepthSurf
// (postfx.h:139-140) and points it at OUR g_intzTex / g_intzSurf in
// InitSSAOResources. That alias holds NO reference — postfx.cpp:2996-3000
// treats it as an alias precisely so the texture is released once, by us.
// The price is that the alias can only be healed by an explicit NULL, and
// its re-alias guard is one-shot on NULL (postfx_ssao.cpp:79
// `if(!g_ssaoDepthTex && g_intzTex)`): postfx.cpp:3080-3083 documents the
// failure mode verbatim — free g_intzTex without dropping the alias and
// `g_ssaoDepthTex dangles ... use-after-free on the next frame`, because the
// guard never fires again for a non-NULL pointer.
//
// ReleaseDefaultPoolResources() clears the alias after our Reset-time
// release (postfx.cpp:3084), but the release sites INSIDE THIS FILE — the
// lazy recreate and the stale-size recreate in hook_SetDS, plus a
// ReleaseResources call that does not come from that postfx path — have no
// such partner. There the alias outlives the texture it names and every
// downstream depth bind (SSAO, normal-buffer reconstruction, velocity, SMAA
// edge, height fog, motion blur) samples freed memory for the rest of the
// session. Nulling instead of re-pointing is the safe direction: every
// consumer NULL-gates and the main ones re-alias through InitSSAOResources
// (postfx_ssao.cpp:697/1002, postfx.cpp:3568/4116).
//
// Compare-then-NULL only — never Release here: g_intzTex's own reference is
// owned by the release block that calls this, and postfx.cpp:2999 already
// handles the case where the alias is a texture postfx owns outright
// (g_ssaoDepthTex != g_intzTex), which this helper deliberately leaves alone.
static void DpInvalidateSsaoDepthAlias(void)
{
	// Function-local externs: same idiom as the hook_Reset externs below —
	// no postfx.h / skygfx.h edit.
	extern IDirect3DTexture9 *g_ssaoDepthTex;	// postfx.h:139
	extern IDirect3DSurface9 *g_ssaoDepthSurf;	// postfx.h:140
	if(g_ssaoDepthTex == g_intzTex) g_ssaoDepthTex = NULL;
	if(g_ssaoDepthSurf == g_intzSurf) g_ssaoDepthSurf = NULL;
}

// Heal-on-NULL re-alias (2026-11-27, paired with DpInvalidateSsaoDepthAlias).
// Called from BOTH hook_SetDS recreate sites, at the first moment g_intzTex
// AND g_intzSurf are valid again. Heal-on-NULL only.
static void DpRebindSsaoDepthAlias(void)
{
	extern IDirect3DTexture9 *g_ssaoDepthTex;
	extern IDirect3DSurface9 *g_ssaoDepthSurf;
	if(!g_intzTex || !g_intzSurf) return;
	if(g_ssaoDepthTex){
		if(g_ssaoDepthTex != g_intzTex && dbglog_once("intz_rebind"))
			dbglog("[DepthHook] alias non-NULL foreign %p (INTZ=%p) - not rebinding",
			       (void*)g_ssaoDepthTex, (void*)g_intzTex);
		return;
	}
	g_ssaoDepthTex  = g_intzTex;
	g_ssaoDepthSurf = g_intzSurf;
	if(dbglog_once("intz_rebind") || dbglog_throttle("intz_rebind_t"))
		dbglog("[DepthHook] re-alias g_ssaoDepthTex=%p g_ssaoDepthSurf=%p <- g_intzTex=%p surf=%p (device-lifecycle heal)",
		       (void*)g_ssaoDepthTex, (void*)g_ssaoDepthSurf, (void*)g_intzTex, (void*)g_intzSurf);
}

// ============================================================
// Vtable hook: SetDepthStencilSurface (index 39)
// ============================================================
static HRESULT STDMETHODCALLTYPE hook_SetDS(IDirect3DDevice9 *dev, IDirect3DSurface9 *pDS) {
	if(!pDS) {
		// NULL → pass through (unbind)
		return orig_SetDS(dev, NULL);
	}

	// Never let INTZ become the depth-stencil while a suspend window is open:
	// postfx is sampling INTZ as a shader resource right now, so binding it as
	// the DS as well would be a texture/depth-stencil feedback loop (rejected /
	// undefined per D3D9's INTZ constraints). Suspend already left the DS NULL
	// and disabled Z for the whole window, so dropping the bind is invisible to
	// the pass; Restore re-binds the real DS when the window closes. This must
	// run BEFORE the pDS==g_intzSurf passthrough below, otherwise a mid-window
	// SetDS(INTZ) would slip straight through.
	if(g_depthSuspended) {
		if(pDS == g_intzSurf)
			return orig_SetDS(dev, NULL);
		// A mid-window SetDS with the caller's own surface (the game DS) is a
		// legitimate depth-consuming pass — pass it through raw, no substitution.
		return orig_SetDS(dev, pDS);
	}

	// Prevent double-substitution: if we already substituted, let it through
	if(pDS == g_intzSurf) {
		return orig_SetDS(dev, pDS);
	}

	// First-frame stability: defer INTZ substitution until the same dims are
	// seen on 2+ consecutive SetDS calls.
	//
	// The dims MUST come from the TRUSTED screen size (RsGlobal), not the live
	// Scene.camera raster: outdoors the reflection/corona sub-renders repoint
	// Scene.camera at a non-screen raster between ordinary SetDS calls
	// (skygfx_dbg.log: "[FxAlpha] Coronas.Reflections camRas=... 2048x1024 !=
	// screen 1920x1080 — non-screen raster live"). Reading the live raster here
	// reset s_dsStableCount to 1 on every such call, so dimsStable dropped for
	// the following screen frame and the INTZ substitution was skipped. With
	// no substitution the geometry depth writes go to the plain game DS while
	// every INTZ consumer (velocity buffer, SSAO, SMAA motion/depth edge pass,
	// water depth copy) keeps reading the FROZEN INTZ contents — stale depth
	// reprojected through the velocity buffer covers the outdoor frame in
	// motion/edge garbage while the indoor frame (no reflection swaps) stays
	// clean. RsGlobal falls back to the live raster only before Rs init, which
	// is the startup-only window this guard exists for.
	{
		int cw = 0, ch = 0;
		if(!DpGetTrustedScreenSize(&cw, &ch)) {
			RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
			if(camRas) { cw = camRas->width; ch = camRas->height; }
		}
		if(cw > 0 && ch > 0) {
			if(cw == s_lastDsW && ch == s_lastDsH) {
				if(s_dsStableCount < 999) s_dsStableCount++;
			} else {
				s_lastDsW = cw;
				s_lastDsH = ch;
				s_dsStableCount = 1;
			}
		}
	}
	bool dimsStable = (s_dsStableCount >= 2);

	// Lazy recreate INTZ after device Reset: if we need substitution but
	// INTZ was released, recreate it now. Guards against device-lost.
	// Prefer the trusted screen dims (RsGlobal) — the live camera raster can
	// be the transient swap raster during the geometry phase, and an INTZ
	// created at that size fails SetDS on every normal-resolution frame.
	if(!g_intzSurf && g_hookInstalled && g_intzSupported) {
		int lw = 0, lh = 0;
		if(!DpGetTrustedScreenSize(&lw, &lh)) {
			RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
			if(camRas) { lw = camRas->width; lh = camRas->height; }
		}
		if(lw >= 64 && lh >= 64) {
			// Release a stale texture first: if a previous create made the
			// texture but GetSurfaceLevel failed, g_intzTex is non-NULL while
			// g_intzSurf is NULL and CreateTexture into it would fail/leak.
			// Drop postfx's raw alias first (it compares against the pointer
			// we are about to free) — see DpInvalidateSsaoDepthAlias.
			DpInvalidateSsaoDepthAlias();
			if(g_intzTex) { g_intzTex->Release(); g_intzTex = NULL; }
			HRESULT hr = dev->CreateTexture(lw, lh, 1, D3DUSAGE_DEPTHSTENCIL,
				(D3DFORMAT)MAKEFOURCC('I','N','T','Z'),
				D3DPOOL_DEFAULT, &g_intzTex, NULL);
			if(SUCCEEDED(hr)) {
				g_intzTex->GetSurfaceLevel(0, &g_intzSurf);
				DpRebindSsaoDepthAlias();
				g_dsWidth = lw;
				g_dsHeight = lh;
				dbglog("DepthHook: lazy INTZ recreate %dx%d after Reset", lw, lh);
			} else {
				dbglog("DepthHook: lazy INTZ recreate failed hr=0x%08X (will retry)", hr);
			}
		}
	}

	// Identify the main scene DS by TRUSTED screen dims (RsGlobal), falling
	// back to the live camera raster only when RsGlobal is not yet valid.
	// Matching against the live raster during a camera-raster swap frame
	// caches the swap raster's DS as g_gameDS — Restore would then rebind a
	// DS that is the wrong size for the screen RT and the rebind fails.
	int tw = 0, th = 0;
	bool haveTrusted = DpGetTrustedScreenSize(&tw, &th);
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	int matchW = haveTrusted ? tw : (camRas ? camRas->width : 0);
	int matchH = haveTrusted ? th : (camRas ? camRas->height : 0);

	D3DSURFACE_DESC desc;
	if(matchW > 0 && SUCCEEDED(pDS->GetDesc(&desc)) &&
	   (int)desc.Width == matchW && (int)desc.Height == matchH) {
		// This is the main scene DS.  Cache always, substitute only when stable.
		if(g_gameDS != pDS) {
			if(g_gameDS) g_gameDS->Release();
			g_gameDS = pDS;
			g_gameDS->AddRef();
		}

		// INTZ size must match the DS being replaced — D3D9 rejects a DS
		// smaller than the current RT, and a stale-size INTZ (created during
		// a camera-raster swap frame) makes every substitution SetDS fail and
		// leaves the device on a stale/NULL DS. Recreate at the DS's own dims
		// when they disagree; if that fails, skip substitution this frame.
		if(g_intzSurf && dimsStable) {
			D3DSURFACE_DESC izd;
			if(SUCCEEDED(g_intzSurf->GetDesc(&izd)) &&
			   ((int)izd.Width != (int)desc.Width || (int)izd.Height != (int)desc.Height)) {
				dbglog("DepthHook: INTZ %dx%d stale vs DS %dx%d — recreating",
				       (int)izd.Width, (int)izd.Height, (int)desc.Width, (int)desc.Height);
				// Freeing g_intzTex here orphans postfx's raw alias with NO
				// heal: InitSSAOResources' re-alias guard is one-shot on NULL
				// (postfx_ssao.cpp:79), so a live g_ssaoDepthTex would keep
				// naming the released texture for the rest of the session
				// (postfx.cpp:3080-3083 use-after-free class). Drop it first.
				DpInvalidateSsaoDepthAlias();
				g_intzSurf->Release(); g_intzSurf = NULL;
				if(g_intzTex) { g_intzTex->Release(); g_intzTex = NULL; }
				HRESULT hr = dev->CreateTexture(desc.Width, desc.Height, 1,
					D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I','N','T','Z'),
					D3DPOOL_DEFAULT, &g_intzTex, NULL);
				if(SUCCEEDED(hr)) {
					g_intzTex->GetSurfaceLevel(0, &g_intzSurf);
					DpRebindSsaoDepthAlias();
					g_dsWidth = (int)desc.Width;
					g_dsHeight = (int)desc.Height;
					dbglog("DepthHook: INTZ recreated %dx%d", (int)desc.Width, (int)desc.Height);
				} else {
					dbglog("DepthHook: INTZ recreate failed hr=0x%08X (no substitution this frame)", hr);
				}
			}
			if(g_intzSurf) {
				// INTZ is about to become the depth-stencil: drop it from any
				// sampler a previous pass left it on (see DpUnbindIntzFromSamplers).
				DpUnbindIntzFromSamplers(dev);
				return orig_SetDS(dev, g_intzSurf);
			}
		}
	}

	// Small surface (reflection cam, env map, etc.) → pass through
	return orig_SetDS(dev, pDS);
}

// ============================================================
// Vtable hook: Reset (index 16)
// ============================================================
// Forward declaration of postfx's pool resource release
extern void ReleaseDefaultPoolResources(void);
extern void OnDeviceReset(void);
// pipelinecommon.cpp — drops the CreateShaders one-shot guard + forces the
// next CreateShaders pass to recreate every handle (device Reset dead-handles
// them). No skygfx.h edit: same function-local extern idiom used above.
extern void Pipeline_InvalidateShaders(void);
// debugmenu_theme.cpp — ImGui's DX9 vertex/index buffers and font atlas
// live in D3DPOOL_DEFAULT. Invalidate them before Reset and rebuild after;
// both are no-ops until the menu backend has initialised. Same
// function-local extern idiom: no skygfx.h edit.
extern void UI_ImGuiInvalidateDeviceObjects(void);
extern void UI_ImGuiCreateDeviceObjects(void);

static HRESULT STDMETHODCALLTYPE hook_Reset(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *pParams) {
	// Release ALL D3DPOOL_DEFAULT resources BEFORE calling original Reset
	// (D3D9 rule: all DEFAULT-pool resources must be released before Reset)
	// This includes INTZ, IBL, normal buffer, pipe chain, SMAA, velocity, SSAO.
	OnDeviceReset();

	// Release game DS separately (not owned by OnDeviceReset)
	if(g_gameDS) { g_gameDS->Release(); g_gameDS = NULL; }
	g_dsWidth = 0;
	g_dsHeight = 0;
	s_lastDsW = 0; s_lastDsH = 0; s_dsStableCount = 0;

	// Clear suspend state so Suspend/Restore doesn't desync after Reset
	g_depthSuspended = false;

	// ImGui's DX9 buffers and font atlas are D3DPOOL_DEFAULT as well: release
	// them while the device is still valid, before the real Reset.
	UI_ImGuiInvalidateDeviceObjects();

	// Universal noise tile (SkyNoise) is D3DPOOL_DEFAULT too: drop it in the
	// pre-Reset/invalidate region so the Reset cannot be failed by a leaked
	// DEFAULT-pool texture. OnDeviceReset below clears its stats.
	SkyNoise::ReleaseDeviceObjects();

	// Water pipe RTs (scene colour / R32F depth / reflection) are
	// D3DPOOL_DEFAULT and are created lazily at tier>=2: a leaked DEFAULT
	// resource makes Reset fail with D3DERR_INVALIDCALL, after which RW's
	// restore path derefs a NULL surface (0xC0000005 at 0x7F9A3C). Release
	// them here, while the device is still valid; they recreate lazily.
	extern void WaterPipe_ReleaseDeviceObjects(void);
	WaterPipe_ReleaseDeviceObjects();

	HRESULT hr = orig_Reset(dev, pParams);

	// Diagnostic: the vanilla RW restore path (D3D9DeviceRestoreVideoMemory)
	// runs UNCONDITIONALLY after this Reset — retail DXCHECK compiles out, so
	// a failed Reset leaves the device lost, GetRenderTarget(0,
	// &_RwD3D9RenderSurface) fails without writing the out-param, and RW's
	// unchecked IDirect3DSurface9_Release(_RwD3D9RenderSurface) derefs NULL
	// (0xC0000005 READ at 0x7F9A3C). Log the failure so a future crash here
	// is immediately attributable to a Reset failure (typically a leaked
	// D3DPOOL_DEFAULT resource).
	if(FAILED(hr))
		dbglog("DepthHook: orig_Reset FAILED hr=0x%08X - RW restore path will run on a lost device", hr);

	// After Reset the device's ZENABLE is the D3D9 default (TRUE with the
	// autodepthstencil), but if a suspend window was open when Reset hit, the
	// rw cache and RW driver cache still hold ZENABLE=FALSE from
	// DepthHook_Suspend's three-layer write. A later RW state flush would push
	// that stale FALSE to the device (Z drift: geometry draws without depth
	// test). Re-seed all three layers to the post-Reset default so they agree
	// with the device.
	if(SUCCEEDED(hr)) {
		// Device Reset dead-handles every shader handle CreateShaders cached
		// and clears the device's shader bindings, while RW's value-compare
		// caches still name the old handles. Invalidate the one-shot guard and
		// rebuild immediately: a dead VS bind fails silently, leaving the
		// previous VS bound (wrong constant layout -> giant/exploded geometry)
		// and fixed-function draws black.
		Pipeline_InvalidateShaders();
		CreateShaders();

		// Lazy shader-latch resetters: those TUs create their shader handles
		// lazily on first use and cache them behind TU-local latches, which
		// CreateShaders/Pipeline_InvalidateShaders do NOT cover. Each resetter
		// clears its latch and nulls its cached device handle so the next use
		// re-creates it against the new device generation, failing open to
		// the existing fallback when a reload fails. Function-local externs:
		// no skygfx.h edit — same idiom as Pipeline_InvalidateShaders above.
		extern void FxResetShaderLatches(void);        // postfx_newfx.cpp (lane L10 provides)
		extern void UWResetShaderLatches(void);        // postfx_underwater.cpp (L10)
		extern void GrassResetShaderLatches(void);     // grasssys.cpp (L11)
		extern void BuildingResetShaderLatches(void);  // buildingPipe.cpp (L11)
		extern void MirrorResetShaderLatches(void);    // mirrorPass.cpp — ALREADY DEFINED at mirrorPass.cpp:576
		FxResetShaderLatches();
		UWResetShaderLatches();
		GrassResetShaderLatches();
		BuildingResetShaderLatches();
		MirrorResetShaderLatches();

		// Canonical frame-boundary state for the new device generation
		// (L1 rw cache + L2 RW driver cache + flush + raw L3). Function-local
		// extern: no skygfx.h edit — same idiom as Pipeline_InvalidateShaders
		// above.
		// stateBaselineEnable gate — SAME rule as the four frame-boundary
		// call sites (main.cpp SceneStart/EffectsExit x3): =0 must skip EVERY
		// baseline call including this one, or the suspect-2 A/B test is not
		// isolating (known gap, fixed 2026-10-30). The ZENABLE re-seed below
		// is deliberately OUTSIDE the gate: it pairs DepthHook_Suspend's raw
		// write and is a hook-lifecycle invariant, not the world baseline.
		extern void pipeApplyWorldBaseline(const char *tag);
		if(!config || config->stateBaselineEnable)
			pipeApplyWorldBaseline("DeviceReset");

		// main.cpp (other lane) — close the corona window so no sprite state
		// from the pre-Reset device is reused against the new one.
		extern void CoronaWindow_Close(void);
		CoronaWindow_Close();

		// Texture-alpha classifier: drop its per-texture cache so the next
		// frame re-classifies against the new device generation.
		extern void TexAlpha_OnDeviceReset(void);
		TexAlpha_OnDeviceReset();

		// Universal noise tile: stats cleared, CPU tile kept. The texture is
		// recreated lazily by the next pipeBindNoise()/BindAndUpload() from the
		// cached CPU bytes (no rebake). ReleaseDeviceObjects already ran in the
		// pre-Reset region above; this is the post-Reset bookkeeping half.
		SkyNoise::OnDeviceReset();

		// IVGrade's pixel shader is created with a raw dev->CreatePixelShader and
		// is NOT covered by CreateShaders/Pipeline_InvalidateShaders. Invalidate
		// it POST-Reset only (pre-Reset would orphan a live device object); the
		// next DrawIVGrade recreates it against the new device generation.
		extern void PostFX_IVGradeInvalidateShader(void);
		PostFX_IVGradeInvalidateShader();

		// Rebuild ImGui's device objects for the new device generation and
		// re-apply the theme style. No-op if the menu never initialised.
		UI_ImGuiCreateDeviceObjects();

		// The device has NO shader bound after Reset, while RW's value-compare
		// caches still name the old (dead) handles: seed both bookkeeping
		// globals to none so the next RW set is a real cache transition instead
		// of a cache-hit skip over a dead handle.
		*(void**)0x8E2448 = NULL;	// _rwD3D9LastVertexShaderUsed
		*(void**)0x8E244C = NULL;	// _rwD3D9LastPixelShaderUsed

		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
		RwD3D9SetRenderState(D3DRS_ZENABLE, TRUE);
		dev->SetRenderState(D3DRS_ZENABLE, TRUE);
	}

	// INTZ will be recreated lazily on next SetDS (first frame after reset)
	return hr;
}

// ============================================================
// Public API
// ============================================================
void DepthHook_Install(IDirect3DDevice9 *dev) {
	DBGLOG_ENTER("DepthHook_Install");
	if(g_hookInstalled) return;
	if(!dev) return;

	// Startup device-Reset crash fix (0x7F9A3C): the Reset hook is LIFECYCLE,
	// not a feature — it owns the pre-Reset D3DPOOL_DEFAULT release sequence
	// (OnDeviceReset / game DS / ImGui / SkyNoise / water RTs) and the
	// post-Reset recreate sequence (shaders, latches, baseline, corona,
	// texalpha, noise, ImGui). Skipping it when depthHookEnable=0 leaves every
	// DEFAULT-pool resource alive, the loading->gameplay Reset fails with
	// D3DERR_INVALIDCALL, and RW's restore path derefs the NULL back buffer
	// (0xC0000005 at 0x7F9A3C). So the Reset vtable hook is ALWAYS installed;
	// depthHookEnable gates ONLY the depth-surface hooking (SetDS + INTZ
	// substitution). With the depth hook off, every INTZ-dependent path
	// (hook_SetDS / Suspend / Restore) no-ops on g_intzSurf == NULL.
	bool depthHookOn = (config && config->depthHookEnable);
	if(!depthHookOn)
		dbglog("DepthHook: depth-surface hooking disabled by config (depthHookEnable=0) - Reset hook still installed");

	// Install the WndProc guard here (device creation = window exists, still
	// before frame #1) so the vanilla WM_ACTIVATEAPP media-control race
	// (gta_sa.exe+0x3480DB) is guarded from the first message. The ImGui-time
	// install was too late — the crash precedes the first ImGui frame.
	extern void UI_InstallWndProcGuard(IDirect3DDevice9 *device);
	UI_InstallWndProcGuard(dev);

	dbglog("DepthHook: installing vtable hooks on device %p", dev);

	// Find the vtable
	// IDirect3DDevice9 vtable layout:
	//   Index 16: Reset
	//   Index 39: SetDepthStencilSurface
	void **vtable = *(void***)dev;

	// Save originals
	orig_Reset = (ResetType)vtable[16];
	orig_SetDS = (SetDSType)vtable[39];

	// Reset hook: ALWAYS (lifecycle owner of the pre/post-Reset sequences).
	DWORD oldProtect = 0;
	VirtualProtect(&vtable[16], sizeof(void*), PAGE_READWRITE, &oldProtect);
	vtable[16] = (void*)hook_Reset;
	VirtualProtect(&vtable[16], sizeof(void*), oldProtect, &oldProtect);

	// Depth-surface hook (SetDepthStencilSurface + INTZ substitution): gated
	// on depthHookEnable. orig_SetDS stays the saved real vtable pointer, so
	// the (unreachable-while-INTZ-less) Suspend/Restore helpers would still
	// call the true function if they ever ran.
	if(depthHookOn) {
		VirtualProtect(&vtable[39], sizeof(void*), PAGE_READWRITE, &oldProtect);
		vtable[39] = (void*)hook_SetDS;
		VirtualProtect(&vtable[39], sizeof(void*), oldProtect, &oldProtect);
	}

	g_hookedDev = dev;
	g_hookInstalled = true;

	// Register scope tags for crash backtrace
	diag_registerScope("DepthHook_Install", (void*)DepthHook_Install);
	diag_registerScope("DepthHook_Suspend", (void*)DepthHook_Suspend);
	diag_registerScope("DepthHook_Restore", (void*)DepthHook_Restore);
	diag_registerScope("DepthHook_ReleaseResources", (void*)DepthHook_ReleaseResources);

	// Create INTZ resources now — prefer the trusted screen dims (RsGlobal);
	// the camera raster at install time can be the transient swap raster
	// (2048x1024), and an INTZ created at that size fails SetDS on every
	// normal-resolution frame (D3D9 rejects a DS smaller than the RT).
	// Depth-surface behaviour: only when the depth hook is enabled (the lazy
	// recreate in hook_SetDS is likewise unreachable when it is not).
	if(depthHookOn) {
		int iw = 0, ih = 0;
		if(!DpGetTrustedScreenSize(&iw, &ih)) {
			RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
			if(camRas) { iw = camRas->width; ih = camRas->height; }
		}
		CreateINTZResources(dev, iw, ih);
	}

	dbglog("DepthHook: installed successfully (resetHook=always, depthHook=%s, INTZ=%s)",
	       depthHookOn ? "on" : "off", g_intzSupported ? "yes" : "no");
}

// ============================================================
// Depth-dim assertion (H5 front-buffer / depth UV-stretch guard)
// ============================================================
// The front buffer (CPostEffects::pRasterFrontBuffer, exe address 0xC402D8) is
// the game's padded 2048² raster, while INTZ is created at the TRUSTED screen
// dims (RsGlobal — see DepthHook_Install / CreateINTZResources) and the camera
// raster is the real 1920x1080 screen. Depth-consuming passes draw a
// screen-space quad sized to the LIVE camera raster and sample INTZ with UV
// 0..1; if the live camera raster ever disagrees with the INTZ dims (transient
// non-screen raster live mid-pass), those depth taps stretch silently —
// motion-blur/velocity/smaa/ssao edge garbage with no log trace. This helper
// turns that mismatch into a throttled, named receipt. It is a cheap no-op
// (one surface GetDesc + one camera-raster read) whenever the dims agree.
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
// Clear INTZ depth at frame start (Fix 1: stale-INTZ root cause).
// The game clears gameDS every frame, but with INTZ substitution the
// depth writes go to INTZ — which was NEVER cleared. Combined with
// ZWRITE=0 leaks (water/sprite/glyph draws), INTZ accumulates stale
// depth that postfx consumers (SSAO/DOF/water) read as current.
// Call from frameBoundaryCloseAndBaseline at SceneStart, before geometry.
// ============================================================
void DepthHook_ClearDepth(void)
{
	if(!g_hookInstalled || !g_intzSurf) return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;
	// Clear only the Z buffer on INTZ. Use the raw orig_SetDS to bind INTZ
	// (bypasses hook_SetDS which would re-substitute), clear, then restore.
	// Suspend/Restore are NOT needed here — this runs at frame start before
	// any postfx pass, so INTZ is not being sampled as a shader resource.
	IDirect3DSurface9 *prevDS = NULL;
	dev->GetDepthStencilSurface(&prevDS);
	if(prevDS != g_intzSurf)
		orig_SetDS(dev, g_intzSurf);
	// Clear only — D3D Clear ignores ZWRITEENABLE, so no render-state touch is
	// needed here. The canonical ZWRITE contract is owned by zfix
	// (pipeEnforceDepthContract, pipelinecommon.cpp) at every pipe entry; a
	// global force here only fights the game's per-pass ZWRITE (postfx/water/
	// sprite tails legitimately leave 0) and is what made the depth hook leak
	// ZWRITE drift into the 2D/ImGui path.
	D3DRECT clearRect = { 0, 0, (LONG)g_dsWidth, (LONG)g_dsHeight };
	dev->Clear(1, &clearRect, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
	if(prevDS && prevDS != g_intzSurf)
		orig_SetDS(dev, prevDS);
	if(prevDS) prevDS->Release();
	if(dbglog_once("depth_clear"))
		dbglog("[DepthHook] clear INTZ depth %dx%d at frame start", (int)g_dsWidth, (int)g_dsHeight);
}

void DepthHook_Suspend(void) {
	if(!g_hookInstalled || !g_intzSurf) return;
	if(g_depthSuspended) {
		dbglog("DepthHook: WARNING unbalanced Suspend (already suspended)");
		return;
	}

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;

	// Depth-dim assertion: at the universal pre-sample choke point every INTZ
	// consumer passes through (velocity, SSAO, SMAA edge, pipe chain, height
	// fog, underwater, motion blur), name any live-camRas/INTZ size mismatch.
	DepthHook_AssertDepthDims("suspend");

	// Save the authoritative device ZENABLE + ZWRITE (layer 3).
	dev->GetRenderState(D3DRS_ZENABLE, &g_savedZenable);
	dev->GetRenderState(D3DRS_ZWRITEENABLE, &g_savedZwrite);

	// Unbind depth-stencil and disable Z so INTZ can be sampled
	// We pass NULL DS directly (not through our hook, which would substitute)
	orig_SetDS(dev, NULL);

	// Three-layer Z disable (rw cache / RwD3D9 driver cache / raw device).
	// The rw+driver cache writes stop a later pending flush from re-enabling Z
	// mid-window; the raw write is what the next draw actually sees.
	Transparency_SetZEnabled(false);

	g_depthSuspended = true;
}

void DepthHook_Restore(void) {
	// Close the suspend window UNCONDITIONALLY — do NOT gate on g_intzSurf or
	// g_hookInstalled. If INTZ was released mid-window (device reset / pool
	// loss) an early return here would leave the device with ZENABLE=FALSE and
	// a NULL DS outside the window: Z drift until the next frame's postfx
	// Save/RestoreRawGeomStates happened to repair it. The depth hook must
	// close its own window and never rely on the postfx wrap to undo it.
	if(!g_depthSuspended) {
		// Only warn when a window should have been open. If the hook/INTZ never
		// activated, Suspend was a no-op, so this is a benign no-op too (avoids
		// per-pass log spam when INTZ is unsupported / depthHook disabled).
		if(g_hookInstalled && g_intzSurf)
			dbglog("DepthHook: WARNING unbalanced Restore (not suspended)");
		return;
	}

	IDirect3DDevice9 *dev = d3d9device;
	g_depthSuspended = false;	// window is closed even if the device is gone

	if(!dev) return;

	// Re-enable Z to the saved value on ALL THREE layers (rw cache / RwD3D9
	// driver cache / raw device) so none is left disagreeing with the device.
	Transparency_SetZEnabled(g_savedZenable ? true : false);
	// Restore ZWRITE to canonical TRUE — the captured value at Suspend time is
	// commonly the leaked 0 from the 2D/HUD tail (the bug state). Restoring it
	// verbatim leaves ZWRITE=0 going into the next frame's opaque geometry, so
	// peds/CJ never write depth (see-through meshes, wrong draw order, peds
	// clipped by stale depth). zfix (pipeEnforceDepthContract) only repairs at
	// pipe entries, which the main ped/character pass does not all cross.
	Transparency_SetZWrite(true);

	// Re-substitute INTZ directly: leave the window on the SAME surface
	// hook_SetDS would install for the next screen SetDepthStencilSurface, so
	// the device never parks on the plain g_gameDS in between.
	//
	// Why the old contract (bind g_gameDS here; INTZ re-substituted on the
	// next SetDepthStencilSurface through hook_SetDS) failed in the field:
	// that re-issue is SetDepthStencilSurface(g_gameDS) — the very pointer
	// RW's value-cache already holds — so the call is suppressed, hook_SetDS
	// never runs, and the device stays on g_gameDS. Every INTZ consumer then
	// reads a surface the scene is no longer writing: the water flush's
	// PostFX_CopyDepthToTexture sees oldDS != g_intzSurf (postfx_ssao.cpp:413
	// — the only remaining bail) and returns false, so depthValid=0 kills the
	// refraction-validity / shore-foam / caustics guards and foreground
	// geometry bleeds into the water sheet (waterline ghost/band; the
	// vehiclePipe split is the tell — CAR_MODERN's RenderSphereReflections
	// re-issues SetDS and substitutes, CAR_GTAIV/Leeds do not).
	//
	// orig_SetDS is the RAW runtime vtable pointer saved at install
	// (DepthHook_Install, vtable[39]), so this bind bypasses hook_SetDS AND
	// every RW/driver value cache: nothing on the path can suppress it. It is
	// a SINGLE bind — Suspend already left the device on NULL, so there is no
	// NULL-then-INTZ unbind window.
	//
	// Gate: g_intzSurf only (depthHookEnable=0 / INTZ-not-yet-created skips
	// this block entirely and the g_gameDS path below runs byte-identically
	// to the old behaviour), and only when both descs are readable and INTZ
	// is at least as large as the bound RT — D3D9 rejects a DS smaller than
	// the RT, and a failed bind would leave DS=NULL with ZENABLE=TRUE (every
	// draw fails, world blank). Anything unverifiable falls through to the
	// old g_gameDS rebind.
	if(g_intzSurf) {
		D3DSURFACE_DESC izd;
		bool intzFits = false;	// stays false unless BOTH descs are readable
		if(SUCCEEDED(g_intzSurf->GetDesc(&izd))) {
			IDirect3DSurface9 *boundRT = NULL;
			if(SUCCEEDED(dev->GetRenderTarget(0, &boundRT)) && boundRT) {
				D3DSURFACE_DESC rtd;
				if(SUCCEEDED(boundRT->GetDesc(&rtd)))
					intzFits = ((int)izd.Width >= (int)rtd.Width &&
					            (int)izd.Height >= (int)rtd.Height);
				boundRT->Release();
			}
		}
		if(intzFits) {
			// INTZ becomes the DS: drop it from any sampler a pass left it on
			// (D3D9 texture/depth-stencil feedback rule — same scrub the
			// hook_SetDS substitution runs; a no-op when the passes already
			// unbound it, which they do before calling Restore).
			DpUnbindIntzFromSamplers(dev);
			orig_SetDS(dev, g_intzSurf);
			// Throttled additive receipt (tag bucket 491 — no FNV collision
			// with any existing dbglog_throttle tag): proves the rebind in the
			// next session's log, and verifies the device really reports INTZ
			// afterwards (same pointer-identity test postfx_ssao.cpp:413 uses).
			if(dbglog_throttle("restore_intz")) {
				IDirect3DSurface9 *nowDS = NULL;
				dev->GetDepthStencilSurface(&nowDS);
				bool onIntz = (nowDS == g_intzSurf);
				if(nowDS) nowDS->Release();
				dbglog("[DepthHook] restore re-substituted INTZ (deviceDS_is_intz=%d)",
				       onIntz ? 1 : 0);
			}
			return;
		}
		// INTZ too small for the bound RT, or either desc unreadable: fall
		// through to the g_gameDS rebind below — byte-identical to today.
	}

	// Fallback: re-bind the game DS directly (bypasses hook). Reached only
	// when INTZ is absent or does not fit the bound RT.
	if(g_gameDS) {
		// Poisoned-cache guard: g_gameDS is cached by matching the surface's
		// dims against the screen. A camera-raster swap frame can poison it
		// with the swap raster's DS (wrong size for the screen RT) — rebinding
		// that during the screen phase fails SetDS (D3D9 rejects a DS smaller
		// than the RT), leaving DS=NULL with ZENABLE=TRUE: every draw fails
		// and the world goes blank. Verify the size first; drop a poisoned
		// cache and fall back to INTZ (Suspend required INTZ to open the
		// window, so it exists whenever a window was open).
		bool gameDsOk = true;
		D3DSURFACE_DESC gdesc;
		if(SUCCEEDED(g_gameDS->GetDesc(&gdesc))) {
			int tw = 0, th = 0;
			if(DpGetTrustedScreenSize(&tw, &th))
				gameDsOk = ((int)gdesc.Width == tw && (int)gdesc.Height == th);
		}
		if(gameDsOk) {
			orig_SetDS(dev, g_gameDS);
		} else {
			dbglog("DepthHook: Restore dropping poisoned gameDS %dx%d",
			       (int)gdesc.Width, (int)gdesc.Height);
			g_gameDS->Release(); g_gameDS = NULL;
			// Falling back to INTZ as the DS: clear it from any sampler first.
			DpUnbindIntzFromSamplers(dev);
			if(g_intzSurf) orig_SetDS(dev, g_intzSurf);
		}
	} else if(g_intzSurf) {
		// INTZ as the DS: clear it from any sampler first (a pass such as the
		// SMAA edge detect / velocity / pipe-chain composite leaves it bound).
		DpUnbindIntzFromSamplers(dev);
		orig_SetDS(dev, g_intzSurf);
	}
}

void DepthHook_ReleaseResources(void) {
	DBGLOG_ENTER("DepthHook_ReleaseResources");
	// Abnormal-release bound: if a suspend window is still open (e.g. device
	// reset / pool loss mid-window), close it BEFORE dropping INTZ. Otherwise
	// Restore could no longer run (no INTZ to re-bind) and the device would be
	// left with ZENABLE=FALSE. Mirrors DepthHook_Restore's three-layer write.
	if(g_depthSuspended) {
		IDirect3DDevice9 *dev = d3d9device;
		g_depthSuspended = false;
		if(dev) {
			Transparency_SetZEnabled(g_savedZenable ? true : false);
		}
	}
	// Drop postfx's raw depth alias BEFORE the pointers go NULL (the helper
	// matches against them) so every release path in this file honours the
	// contract postfx.cpp:3080 documents — not just the Reset chain, where
	// ReleaseDefaultPoolResources re-nulls the alias for us at :3084.
	DpInvalidateSsaoDepthAlias();
	if(g_intzSurf) { dbglog("DepthHook: Release surf=%p", g_intzSurf); g_intzSurf->Release(); g_intzSurf = NULL; }
	if(g_intzTex) { dbglog("DepthHook: Release tex=%p", g_intzTex); g_intzTex->Release(); g_intzTex = NULL; }
}

// Also called from ReleaseDefaultPoolResources in postfx.cpp context
// (we expose the same cleanup path)
