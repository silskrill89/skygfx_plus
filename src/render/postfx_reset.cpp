// =============================================================================
// postfx_reset.cpp - release-only device Reset interception and teardown,
// split out of postfx.cpp: reset-hook state, PresentParamsEqual,
// PostFX_DeviceResetHook, EnsureDeviceResetHook, DeviceResetArmTimerProc,
// PostFX_ArmDeviceResetHookEarly, s_resetRel and OnDeviceReset.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved
// definition is byte-identical to the original apart from the linkage edits
// below. Linkage edits: `static` stripped from EnsureDeviceResetHook
// (declared in postfx_internal.h; called from ColourFilter_switch in the
// residue until the colourfilter_switch step). OnDeviceReset is declared in
// postfx.h; ResetRelCounts is in postfx_internal.h; s_resetRel was already
// external and keeps its definition here (read by ReleaseDefaultPoolResources
// in the residue and ReleasePipeChainClassifyResources).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"
#include "debugmenu_theme.h"
#include "statecontract.h"

// ---------------------------------------------------------------------------
// Release-only device Reset interception.
//
// D3D9 requires every D3DPOOL_DEFAULT resource to be released before
// IDirect3DDevice9::Reset. The game's Present path (RwD3D9RasterShowRaster)
// calls Reset and then GetRenderTarget and DISCARDS both HRESULTs; when Reset
// fails because a DEFAULT-pool resource is still alive, GetRenderTarget
// leaves its output NULL and the game dereferences it (0x7F9A3C crash class:
// "instruction at 0x7F9A3C referenced memory at 0x0").
//
// This hook runs our release path (OnDeviceReset) BEFORE chaining to the
// original Reset. It creates nothing and does no depth substitution - the
// INTZ depth hook is gone; this only releases what we own.
//
// Install is vtable-verified before patching (vtable readable under SEH, the
// Reset slot must point at executable memory); on mismatch nothing is
// patched and the reason is logged. All SEH frames here are POD-only.
// ---------------------------------------------------------------------------
typedef HRESULT (STDMETHODCALLTYPE *PostFXResetFn)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
static PostFXResetFn s_origDeviceReset = NULL;
static IDirect3DDevice9 *s_resetHookedDevice = NULL;

// Declared locally (same idiom as _rwD3D9RenderStateFlushCache): defined in
// pipeline_state.cpp.
void PipelineState_DropStateBlockCache(const char *why);

// Reset generation + receipt state. Every [RESET] line below is emitted at
// most once per IDirect3DDevice9::Reset call (this hook runs once per Reset),
// so they are deliberately UNTHROTTLED: they can never spam a per-frame path,
// and a truncated log still shows exactly how far the last Reset got.
static unsigned s_resetGen = 0;

// [ResetChurn] receipt state: consecutive-Reset detection. During load the
// game can call IDirect3DDevice9::Reset many times (each Present on a lost
// device retries) and every call costs a full device Reset. This tracks the
// previous Reset so the receipt can show the interval and whether the
// presentation contract is unchanged. same_params=1 means the SAME device
// object received a Reset whose D3DPRESENT_PARAMETERS are field-for-field
// identical to the previous one - a different IDirect3DDevice9 is a device
// re-creation, not a retry, so it never counts as churn.
//
// Decision (why nothing is skipped on a same_params hit): every resource the
// release path hands back is D3DPOOL_DEFAULT, and D3D9 REQUIRES all of those
// to be released before Reset - skipping the release would make Reset fail.
// The only cached non-default-pool item dropped per Reset is the 13 Fx
// pixel-shader handles (shader objects survive Reset on the same device), but
// that reload is marginal next to the driver Reset itself and dropping them
// every Reset is also the existing guarantee that a later device re-creation
// never inherits stale handles. So the receipt reports churn; it does not
// suppress it.
static IDirect3DDevice9 *s_lastResetDev = NULL;
static D3DPRESENT_PARAMETERS s_lastResetParams;
static bool s_haveLastReset = false;
static DWORD s_lastResetTick = 0;

// Reset-churn latch/backoff (perf plan §11): after kResetChurnFailLatch
// consecutive failing Resets, skip the heavy pre-Reset release/probe/log work
// for a short cooldown but STILL call the original Reset so recovery happens
// promptly (e.g. device returns after alt-tab / transient invalid-call window).
// First kResetChurnFailLatch failures do full release/restore (genuine
// reset/resize/alt-tab). A successful Reset clears the latch. Suppressed churn
// emits one throttled summary line/sec instead of per-attempt [RESET]/[ResetChurn].
static const int kResetChurnFailLatch = 3;
static const DWORD kResetChurnSuppressCooldownMs = 1000;
static int s_resetConsecutiveFailures = 0;
static DWORD s_resetSuppressUntilTick = 0;
static unsigned s_resetChurnAttempts = 0;
static unsigned s_resetChurnFailures = 0;
static unsigned s_resetChurnSuppressed = 0;
static DWORD s_resetChurnLastSummaryTick = 0;

// Field-for-field: D3DPRESENT_PARAMETERS can carry uninitialised padding from
// the caller, so memcmp would report false differences.
static bool PresentParamsEqual(const D3DPRESENT_PARAMETERS *a, const D3DPRESENT_PARAMETERS *b)
{
	if(!a || !b)
		return false;
	return a->BackBufferWidth == b->BackBufferWidth
		&& a->BackBufferHeight == b->BackBufferHeight
		&& a->BackBufferFormat == b->BackBufferFormat
		&& a->BackBufferCount == b->BackBufferCount
		&& a->MultiSampleType == b->MultiSampleType
		&& a->MultiSampleQuality == b->MultiSampleQuality
		&& a->SwapEffect == b->SwapEffect
		&& a->hDeviceWindow == b->hDeviceWindow
		&& a->Windowed == b->Windowed
		&& a->EnableAutoDepthStencil == b->EnableAutoDepthStencil
		&& a->AutoDepthStencilFormat == b->AutoDepthStencilFormat
		&& a->Flags == b->Flags
		&& a->FullScreen_RefreshRateInHz == b->FullScreen_RefreshRateInHz
		&& a->PresentationInterval == b->PresentationInterval;
}

static HRESULT STDMETHODCALLTYPE PostFX_DeviceResetHook(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *params)
{
	const unsigned gen = s_resetGen;
	const DWORD nowTick = GetTickCount();
	const unsigned intervalMs = s_haveLastReset ? (DWORD)(nowTick - s_lastResetTick) : 0;
	const int sameParams = (s_haveLastReset && dev == s_lastResetDev
		&& PresentParamsEqual(&s_lastResetParams, params)) ? 1 : 0;

	// [ResetChurn] latch (perf plan §11): repeated failing same-params Reset
	// calls (exit/device-lost churn) can run thousands/sec and each did a full
	// release+probe+log pass before the failing original Reset. After the first
	// kResetChurnFailLatch consecutive failures we keep calling the original
	// Reset (so recovery is immediate once it can succeed) but skip the heavy
	// pre-Reset work and per-attempt logs for a 1s cooldown. One full probe
	// attempt runs after each cooldown window; first failures still do full work.
	s_resetChurnAttempts++;
	const bool suppressHeavy = (s_resetConsecutiveFailures >= kResetChurnFailLatch)
		&& ((int)(s_resetSuppressUntilTick - nowTick) > 0);

	if(suppressHeavy){
		s_resetChurnSuppressed++;
		if(s_resetChurnLastSummaryTick == 0
		|| (DWORD)(nowTick - s_resetChurnLastSummaryTick) >= 1000){
			dbglog("[ResetChurn] summary attempts=%u failures=%u suppressed=%u consec_fail=%d same_params=%d interval_ms=%u cooldown_ms=%u",
				s_resetChurnAttempts, s_resetChurnFailures, s_resetChurnSuppressed,
				s_resetConsecutiveFailures, sameParams, intervalMs,
				(unsigned)kResetChurnSuppressCooldownMs);
			s_resetChurnLastSummaryTick = nowTick;
		}
	}else{
		dbglog("[RESET] enter gen=%u", gen);
		// [ResetChurn]: emitted first (before any release can fault) so a
		// truncated log still shows the churn pattern of the last Reset.
		dbglog("[ResetChurn] gen=%d interval_ms=%d same_params=%d",
			(int)gen, (int)intervalMs, sameParams);
	}
	s_lastResetDev = dev;
	if(params)
		s_lastResetParams = *params;
	else
		memset(&s_lastResetParams, 0, sizeof(s_lastResetParams));
	s_haveLastReset = true;
	s_lastResetTick = nowTick;

	if(!suppressHeavy){
		// Release every DEFAULT-pool resource we own before the device Reset.
		// SEH-guarded: a fault in the release path must never stop the real
		// Reset from running.
		__try {
			OnDeviceReset();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("[PostFX] OnDeviceReset faulted in Reset hook - continuing with original Reset");
		}

		// Still-bound probe (read-only): a bound DEFAULT-pool texture/RT keeps a
		// device reference of its own even after our releases, so Reset can fail
		// or hang while the game keeps rendering on a dying device. Enumerate
		// what is bound right now, then drop the probe references our Get* calls
		// took (nothing is unbound - the binds stay exactly as they are).
		// SEH-guarded: every call here runs on a possibly dying device. POD-only
		// locals in the guarded frame.
		void *sbTex[8] = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
		void *sbRt0 = NULL;
		void *sbDs = NULL;
		__try {
			for(UINT stage = 0; stage < 8; stage++){
				IDirect3DBaseTexture9 *tex = NULL;
				if(SUCCEEDED(dev->GetTexture(stage, &tex)) && tex){
					sbTex[stage] = (void*)tex;
					tex->Release();	// probe reference only
				}
			}
			IDirect3DSurface9 *rt0 = NULL;
			if(SUCCEEDED(dev->GetRenderTarget(0, &rt0)) && rt0){
				sbRt0 = (void*)rt0;
				rt0->Release();	// probe reference only
			}
			IDirect3DSurface9 *ds = NULL;
			if(SUCCEEDED(dev->GetDepthStencilSurface(&ds)) && ds){
				sbDs = (void*)ds;
				ds->Release();	// probe reference only
			}
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("[RESET] stillbound probe faulted (partial enumeration)");
		}
		dbglog("[RESET] stillbound tex0=%p tex1=%p tex2=%p tex3=%p tex4=%p tex5=%p tex6=%p tex7=%p rt0=%p ds=%p",
			sbTex[0], sbTex[1], sbTex[2], sbTex[3], sbTex[4], sbTex[5], sbTex[6], sbTex[7], sbRt0, sbDs);

		// CE-01: a live IDirect3DStateBlock9 is a DEFAULT-pool object, so Reset
		// fails while one is alive. OnDeviceReset above released every other
		// DEFAULT-pool resource; release the state blocks now, after the
		// stillbound probe, before the original Reset. Owning txns keep their
		// ledger data and End becomes a ledger-only restore (block fields NULL).
		// SEH-guarded like the release path: a fault here must never stop the
		// real Reset from running.
		__try {
			StateContract_ReleaseDeviceBlocks();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("[PostFX] StateContract_ReleaseDeviceBlocks faulted in Reset hook - continuing with original Reset");
		}

		// A Reset re-creates every device state: no cached state block from the
		// pre-Reset device can be trusted. Drop it before the original Reset runs.
		// SEH-guarded: this runs on a possibly dying device, like every other call
		// on this path; a fault here must never stop the real Reset.
		__try {
			PipelineState_DropStateBlockCache("device reset");
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("[PostFX] PipelineState_DropStateBlockCache faulted in Reset hook - continuing with original Reset");
		}

		dbglog("[RESET] before Reset hr=pending");
	}

	HRESULT hr = s_origDeviceReset(dev, params);

	if(!suppressHeavy){
		dbglog("[RESET] Reset returned hr=0x%08X", (unsigned)hr);
	}
	// Bump even on failure: the original Reset above always ran and the lazy
	// recreate path keys on this generation either way. NOTE (F3 comment fix):
	// a SUPPRESSED attempt skipped OnDeviceReset() above, so the bump does not
	// imply our default-pool set was released on that particular attempt.
	s_resetGen = gen + 1;
	if(!suppressHeavy){
		dbglog("[RESET] recreate gen=%u ok=%d", s_resetGen, SUCCEEDED(hr) ? 1 : 0);
	}

	if(FAILED(hr)){
		s_resetConsecutiveFailures++;
		s_resetChurnFailures++;
		// F3 (perf-verify): re-arm ONLY when the current cooldown window has
		// already expired (the first failing attempt after it). Re-arming on
		// every suppressed attempt pushed nowTick+1s forward forever during
		// continuous churn, so the advertised one-full-probe-per-cooldown-
		// window never ran while Reset calls kept arriving <1 s apart. With
		// this guard each window ends with exactly one non-suppressed (full
		// release/probe) attempt, which re-arms the next window on failure.
		// Wrap-safe: s_resetSuppressUntilTick==0 (never armed) reads negative,
		// same idiom as the suppressHeavy test above.
		if(s_resetConsecutiveFailures >= kResetChurnFailLatch
		   && (int)(s_resetSuppressUntilTick - nowTick) <= 0){
			s_resetSuppressUntilTick = nowTick + kResetChurnSuppressCooldownMs;
		}
	}else{
		// Successful Reset: clear churn latch/counters so genuine future resets
		// (alt-tab/resize/device re-create) get full release/restore/logging.
		if(s_resetConsecutiveFailures >= kResetChurnFailLatch || s_resetChurnSuppressed > 0){
			dbglog("[ResetChurn] recovered attempts=%u failures=%u suppressed=%u",
				s_resetChurnAttempts, s_resetChurnFailures, s_resetChurnSuppressed);
		}
		s_resetConsecutiveFailures = 0;
		s_resetSuppressUntilTick = 0;
		s_resetChurnAttempts = 0;
		s_resetChurnFailures = 0;
		s_resetChurnSuppressed = 0;
		s_resetChurnLastSummaryTick = 0;
	}

	// CE-01 reset half: a successful Reset re-created every device state at
	// D3D's own defaults while the rw cache still holds the pre-Reset values.
	// Re-author the canonical baseline (canonical profile row + world
	// baseline) and emit one receipt. Only on success - on a lost device the
	// state calls would be no-ops at best. SEH-guarded so the Reset result is
	// never masked. There is no separate alpha-pin restore in this path: the
	// baseline's raw L3 pins bump the raw-write epoch, which invalidates the
	// cached pin (pipeline_state.cpp) instead of restoring a stale one.
	if(SUCCEEDED(hr)){
		__try {
			StateContract_CanonicalReset("reset");
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("[PostFX] StateContract_CanonicalReset faulted after Reset - continuing");
		}
	}

	// Rebuild the ImGui DX9 device objects (D3DPOOL_DEFAULT vertex/index
	// buffers + font texture) after a successful Reset: OnDeviceReset above
	// invalidated them, and without this the menu stays blank until ImGui's
	// lazy recreate. UI_ImGuiCreateDeviceObjects is itself a no-op until
	// ImGui_ImplDX9_Init has succeeded; gate on a live device + init state so
	// the call only runs post-Reset when the device exists. SEH-guarded so a
	// fault here can never mask the Reset result. One bounded receipt per
	// Reset (this hook runs once per Reset): created=1 = rebuild invoked.
	if(SUCCEEDED(hr) && dev){
		int created = 0;
		__try {
			if(UI_ImGuiIsInitialized()){
				UI_ImGuiCreateDeviceObjects();
				created = 1;
			}
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			created = 0;
			dbglog("[PostFX] UI_ImGuiCreateDeviceObjects faulted after Reset - continuing");
		}
		dbglog("[ImGuiReset] created=%d", created);
	}

	if(!suppressHeavy){
		dbglog("[RESET] exit");
	}
	return hr;
}

// Called every frame (ColourFilter_switch). Idempotent; re-arms if the game
// recreated the device (new device object -> new vtable).
void EnsureDeviceResetHook(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || dev == s_resetHookedDevice)
		return;

	// Vtable check (byte-verified install discipline): read the vtable and the
	// Reset slot under SEH, then require the slot to be executable code.
	void **vt = NULL;
	void *slot = NULL;
	__try {
		vt = *(void***)dev;
		if(vt) slot = vt[16];
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		vt = NULL;
		slot = NULL;
	}
	bool slotExecutable = false;
	if(slot){
		MEMORY_BASIC_INFORMATION mbi;
		if(VirtualQuery(slot, &mbi, sizeof(mbi)) == sizeof(mbi))
			slotExecutable = (mbi.State == MEM_COMMIT) &&
				(mbi.Protect & (PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)) != 0;
	}
	if(!vt || !slot || !slotExecutable){
		if(dbglog_throttle("postfx_reset_vtable_bad"))
			dbglog("[PostFX] Reset hook SKIPPED: vtable check failed (dev=%p vt=%p slot=%p exec=%d)",
				(void*)dev, vt, slot, (int)slotExecutable);
		return;
	}
	if(slot == (void*)PostFX_DeviceResetHook){
		s_resetHookedDevice = dev;
		return;
	}

	DWORD oldProtect = 0;
	if(!VirtualProtect(&vt[16], sizeof(void*), PAGE_READWRITE, &oldProtect)){
		dbglog("[PostFX] Reset hook SKIPPED: VirtualProtect failed (err=%lu)", GetLastError());
		return;
	}
	s_origDeviceReset = (PostFXResetFn)slot;
	vt[16] = (void*)PostFX_DeviceResetHook;
	DWORD restored = 0;
	VirtualProtect(&vt[16], sizeof(void*), oldProtect, &restored);
	s_resetHookedDevice = dev;
	dbglog("[PostFX] release-only Reset hook installed (dev=%p orig=%p)", (void*)dev, slot);
}

// ---------------------------------------------------------------------------
// Early arming of the Reset hook.
//
// EnsureDeviceResetHook used to arm only from ColourFilter_switch (first
// rendered frame), but the game can Reset the device during startup, before
// any frame is rendered: DXVK then refuses the Reset ("device still has alive
// losable resources") and the following GetRenderTarget leaves a NULL render
// target (0x7F9A3C crash). DllMain (main.cpp) calls
// PostFX_ArmDeviceResetHookEarly at load time; the device does not exist yet,
// so a WM_TIMER poll arms the hook the moment d3d9device (0xC97C28) is up and
// kills itself once armed. ColourFilter_switch keeps calling
// EnsureDeviceResetHook as a later safety net (and re-arms after device loss).
// ---------------------------------------------------------------------------
static UINT_PTR s_resetArmTimer = 0;
// Bounded arming attempts: if the device exists but its vtable check keeps
// failing, the 10 ms WM_TIMER would otherwise live for the rest of the
// process. After ~30 s the timer kills itself; ColourFilter_switch still
// calls EnsureDeviceResetHook every frame, so arming is never lost.
static unsigned s_resetArmTries = 0;
static const unsigned kResetArmMaxTries = 3000;

static VOID CALLBACK DeviceResetArmTimerProc(HWND, UINT, UINT_PTR, DWORD)
{
	if(!d3d9device)
		return;
	EnsureDeviceResetHook();
	if(s_resetHookedDevice == d3d9device){
		if(s_resetArmTimer)
			KillTimer(NULL, s_resetArmTimer);
		s_resetArmTimer = 0;
		s_resetArmTries = 0;
		return;
	}
	if(++s_resetArmTries >= kResetArmMaxTries){
		if(s_resetArmTimer)
			KillTimer(NULL, s_resetArmTimer);
		s_resetArmTimer = 0;
		dbglog("[PostFX] Reset hook early-arm timer gave up after %u attempts (dev=%p hook-skipped)",
			s_resetArmTries, (void*)d3d9device);
		s_resetArmTries = 0;
	}
}

void PostFX_ArmDeviceResetHookEarly(void)
{
	if(s_resetHookedDevice)
		return;
	EnsureDeviceResetHook();	// no-op until the device exists
	if(s_resetHookedDevice)
		return;
	if(!s_resetArmTimer){
		s_resetArmTries = 0;
		s_resetArmTimer = SetTimer(NULL, 0, 10, DeviceResetArmTimerProc);
	}
}

// Live-resource counts for the [RESET] receipt line, captured BEFORE the
// releases below: every release site NULLs its pointer, so "was non-NULL" ==
// "will be released". External owners (env/fp/water/chars/qdepth/vel-surf) do
// not expose their pointers to postfx, so the receipt marks them ok=<release
// fn invoked> instead of fabricating a count.
ResetRelCounts s_resetRel;

// Central cleanup on device reset (called from depthhook::hook_Reset)
extern void ReleaseEnvMapResources(void);
extern void ReleaseVehiclePipeCaches(void);
extern void ReleaseBuildingPipeCaches(void);
extern void ReleaseNeoCarPipeResources(void);

void OnDeviceReset(void)
{
	// The ImGui D3D9 backend owns D3DPOOL_DEFAULT objects (vertex/index
	// buffers, font texture). A Reset fails while they are alive, so
	// invalidate them before releasing our other default-pool resources.
	UI_ImGuiInvalidateDeviceObjects();

	// Release all D3DPOOL_DEFAULT resources (including luminance targets)
	ReleaseDefaultPoolResources();

	// The FX passes' pixel-shader handles belong to the old device: drop
	// them (and the one-shot load latch) so the next pass reloads through
	// FxLoadShaders/makePS. A failed reload leaves the handle NULL and every
	// pass hits its NULL-handle skip - fail-open.
	FxResetShaderLatches();

	// Release RW-managed caches that survive device reset
	ReleaseEnvMapResources();
	ReleaseVehiclePipeCaches();
	ReleaseBuildingPipeCaches();
	ReleaseNeoCarPipeResources();

	// One receipt line per Reset (OnDeviceReset runs once per Reset from
	// PostFX_DeviceResetHook): what the default-pool release path just freed.
	// Numeric fields count live postfx-owned objects captured before release;
	// ok= marks external owners whose internal counts postfx cannot observe.
	dbglog("[RESET] release smaa=%d ibl=%d normal=%d pipe=%d luma=%d ssao=%d fx=%d misc=%d vel=%d qdepth=ok env=ok veh=ok bld=ok neocar=ok fp=ok water=ok chars=ok",
		s_resetRel.smaa, s_resetRel.ibl, s_resetRel.normal, s_resetRel.pipe,
		s_resetRel.luma, s_resetRel.ssao, s_resetRel.fx, s_resetRel.misc,
		s_resetRel.vel);
	s_resetRel = ResetRelCounts();

	// Reset guard state: never leave the VEH in silent pass-through mode or
	// with a stale phase tag across a device Reset (gap: previously the
	// hoisted DrawSMAA guard flag survived reset).
	// Only drain when no guarded scope is live: each guard does
	// `outerGuard = g_inGuardedIm2DPass; ++depth; ...; g_inGuardedIm2DPass =
	// outerGuard; --depth;`. Zeroing depth/in-guard from inside a live scope
	// would make that scope's restore decrement to -1 and re-arm a stale
	// pass-through; a live scope restores its own saved outerGuard once the
	// Reset hook chain returns.
	if(g_inGuardedIm2DPass == 0){
		g_guardDepth = 0;
		g_renderPhase = "";
	}else{
		dbglog("[PostFxLife] reset guard scope live in_guard=%ld depth=%ld - left for its own restore",
			(long)g_inGuardedIm2DPass, (long)g_guardDepth);
	}
	// Bounded receipt: one line per Reset (this function runs once per Reset).
	dbglog("[PostFxLife] reset gen=%u fxFloatRT=%d in_guard=%ld depth=%ld",
		s_resetGen, s_fxFloatRT ? 1 : 0, (long)g_inGuardedIm2DPass, (long)g_guardDepth);
}
