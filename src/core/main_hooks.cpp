// main_hooks.cpp - role "hooks", split out of main.cpp.
// Function bodies unchanged; only file placement and, where a symbol
// crosses a TU, its linkage changed. Shared declarations:
// main_internal.h.
#include "main_internal.h"
#include "../world/world_zones.h"
#include "../world/world_assets.h"
#include "../race/race_hooks.h"
typedef bool(*UG_EventHook)(void* pData);

// W10 world zone layer (src/world/world_zones.cpp) is staged for the build
// follow-up lane that wires the TU into build/skygfx.vcxproj. Until then the
// install call below resolves to this fail-closed stub (no reads, one-shot
// receipt when enabled); once the TU is linked its real definition wins
// (alternatename only applies when the symbol is otherwise undefined).
extern "C" int WzNotLinked_WorldZones_LoadFromConfig(const Config* cfg, const char* gameDir)
{
	(void)gameDir;
	if(cfg != NULL && cfg->worldZoneEnable != 0 && cfg->legacyFaithful == 0){
		if(dbglog_first("WorldZonesNotLinked"))
			dbglog("[World] zone skip pack=none reason=not_linked");
	}
	return 0;
}
#pragma comment(linker, "/alternatename:?WorldZones_LoadFromConfig@@YAHPBUConfig@@PBD@Z=_WzNotLinked_WorldZones_LoadFromConfig")
// SafeReadableSpan: external linkage (declared in main_internal.h) so
// shadows.cpp (Shadows_InstallLegacyFixes) shares this one implementation.

// from Silent
void __declspec(naked)
rxD3D9DefaultRenderCallback_Hook(void)
{
	_asm
	{
		mov	ecx, [gpCurrentPixelShaderForDefaultCallbacks]
		cmp	eax, ecx	// _rwD3D9LastPixelShaderUsed
		je	rxD3D9DefaultRenderCallback_Hook_Return
		mov	eax, dword ptr ds:[0C97C28h]	// RwD3D9Device
		test	eax, eax
		je	rxD3D9DefaultRenderCallback_Hook_Return
		mov	edx, [eax]
		test	edx, edx
		je	rxD3D9DefaultRenderCallback_Hook_Return
		mov	dword ptr ds:[8E244Ch], ecx
		push	ecx
		push	eax
		mov	ecx, edx
		call	dword ptr [ecx+1ACh]

	rxD3D9DefaultRenderCallback_Hook_Return:
		push	756E17h
		retn
	}
}

// Crash 0x7FAD4D: game default render callback clips with a NULL curCamera on frame 1.
// Both frustum tests are clip-only; return "inside" (eax=1) when camera is NULL.
void __declspec(naked)
FrustumTestSphere_Guard(void)
{
	_asm
	{
		cmp	dword ptr [esp+4], 0	// arg1 = camera
		je	inside
		mov	edx, [esp+8]		// replay overwritten prologue
		mov	eax, [esp+4]
		push	7FAD38h			// resume at original `push esi`
		retn
	inside:
		mov	eax, 1
		retn
	}
}

void __declspec(naked)
FrustumTestBox_Guard(void)
{
	_asm
	{
		cmp	dword ptr [esp+4], 0
		je	inside
		mov	eax, [esp+4]
		mov	edx, [esp+8]
		push	7FAD98h
		retn
	inside:
		mov	eax, 1
		retn
	}
}

// Crash 0x7618F5: game PS-constant uploader 0x7618B0 reads curCamera near/far
// ([curCamera+0x84]/[+0x88]) in its (arg1[3]&3)==1 path. curCamera is NULL before
// the first RwCameraBeginUpdate -> NULL deref. Replay the prologue and, when the
// camera is NULL, zero the two camera-derived slots and continue at the common
// upload tail (same semantics as the game's own al==0 path).
void __declspec(naked)
PSSetCameraConstantD_Guard(void)
{
	_asm
	{
		mov		eax, [esp+4]
		sub		esp, 10h
		mov		al, [eax+3]
		and		al, 3
		cmp		al, 1
		jne		PSCCD_notcam
		mov		edx, dword ptr ds:[0C97B24h]
		test	edx, edx
		je		PSCCD_nocam
		mov		eax, [edx]
		test	eax, eax
		jne		PSCCD_hascam
	PSCCD_nocam:
		mov		dword ptr [esp], 0
		mov		dword ptr [esp+4], 0
		push	761917h
		retn
	PSCCD_hascam:
		push	7618EDh
		retn
	PSCCD_notcam:
		push	7618C0h
		retn
	}
}

void __declspec(naked)
rxD3D9DefaultRenderCallback_VertexShaderHook(void)
{
	_asm
	{
		mov	eax, ecx
		mov	ecx, [gpCurrentVertexShaderForDefaultCallbacks]
		cmp	eax, ecx	// _rwD3D9LastVertexShaderUsed
		je	rxD3D9DefaultRenderCallback_VertexShaderHook_Return
		mov	eax, dword ptr ds : [0C97C28h]	// RwD3D9Device
		test	eax, eax
		je	rxD3D9DefaultRenderCallback_VertexShaderHook_Return
		mov	edx, [eax]
		test	edx, edx
		je	rxD3D9DefaultRenderCallback_VertexShaderHook_Return
		mov	dword ptr ds : [8E2448h] , ecx
		push	ecx
		push	eax
		mov	ecx, edx
		call	dword ptr[ecx + 170h]

		rxD3D9DefaultRenderCallback_VertexShaderHook_Return :
		push	7572E7h
		retn
	}
}
extern RwInt32 ededAtmOffset;
int
myPluginAttach(void)
{
	bool ok = PipelinePluginAttach() && PDSPipePluginAttach() && TexDBPluginAttach()
	       && EDEDPluginAttach();
	if(ok && dbglog_first("EDED_attach"))
		dbglog("[EDED] attached=1 ededAtmOffset=0x%X", (unsigned)ededAtmOffset);
	return ok ? 1 : 0;
}

// Scene-render hooks + envmaphooks were previously installed only from
// InitialiseGame_hook, which is skipped when MoonLoader is present (log:
// "SKIP: InitialiseGame (MoonLoader handles this)"). Consequence under
// MoonLoader: RenderScene_before never runs (ForwardPlus_CullAndUpload,
// DepthHook_Install, SMAA raster init, wind all dead) and
// envmaphooks() never runs (RenderSphereReflections never installed -> the
// real-time env map is never refreshed -> black vehicle reflections).
// installDeferredHooks() is called from BOTH InjectDelayedPatches (early,
// always) and InitialiseGame_hook (legacy path); the guard makes it idempotent.
static void
installDeferredHooks(void)
{
	static bool s_deferredHooksInstalled = false;
	if(s_deferredHooksInstalled){
		dbglog("installDeferredHooks: already installed - skip");
		return;
	}
	s_deferredHooksInstalled = true;

	if(!UG_RegisterEventCallback)
		InterceptCall(&RenderScene_A, RenderScene_hook, 0x53EABF);
	else{
		UG_RegisterEventCallback("EVENT_BEFORE_RENDERSCENE", RenderScene_before);
		UG_RegisterEventCallback("EVENT_AFTER_RENDERSCENE", RenderScene_after);
	}
	dbglog("installDeferredHooks: scene hooks installed");

	void envmaphooks(void);
	envmaphooks();
	dbglog("installDeferredHooks: envmaphooks done");

	// CMirrors::RenderMirrorBuffer (0x53EABA) composite hook. Idempotent
	// (static latch inside mirrorPass.cpp), so the double call path above
	// can never stack hooks.
	mirrorPass_init();
	dbglog("installDeferredHooks: mirrorPass_init done");

	// CShadows static/stored pass hooks under a StateTxn. Gated internally on
	// config->shadowContractEnable (idempotent latch inside shadowContract.cpp).
	ShadowContract_InstallHooks();
	dbglog("installDeferredHooks: ShadowContract_InstallHooks done");
	// Interior shadows are a frame bracket now (InteriorShadows_FrameEnter/Leave
	// in RenderScene_before/after) - there are no hooks to install.

	// [CutsceneLight] (intro-flash lane 3): byte-verified fail-closed
	// function-entry detours on SetLightColoursForPedsCarsAndObjects
	// (0x735D90), SetAmbientColours (0x735D30) and DeActivateDirectional
	// (0x735C70). Idempotent latch inside main_lights.cpp; exact-prologue
	// verified before each write, one bounded install receipt.
	extern void CutsceneLights_InstallHooks(void);
	CutsceneLights_InstallHooks();
	dbglog("installDeferredHooks: CutsceneLights_InstallHooks done");
}

void
installLCMV2Hooks(void)
{
	// Removed - aap's skygfx doesn't hook these and works fine
}

void
InitialiseGame_hook(void)
{
	static int initCount = 0;
	initCount++;
	dbglog("InitialiseGame_hook: entered (call #%d)", initCount);

	if(initCount == 1){
		installDeferredHooks();
		neoInit();
		dbglog("InitialiseGame_hook: neoInit done");
		initTexDB();
		dbglog("InitialiseGame_hook: initTexDB done");
	}else{
		dbglog("InitialiseGame_hook: re-entry detected (call #%d), skipping hooks", initCount);
	}

	dbglog("InitialiseGame_hook: calling original CGame::Initialise...");
	// Make sure the WndProc guard is in place before the original runs (it
	// pumps messages for the intro/loading movies). Fallback only: DllMain's
	// UI_InstallWndProcGuardEarly() normally installed it before the window
	// existed; this covers injected-at-runtime loads. Idempotent.
	UI_InstallWndProcGuard(d3d9device);
	static DWORD s_initCrashCode;
	static EXCEPTION_POINTERS* s_initCrashPtrs;
	g_allowCrashPassThrough = 1;
	__try {
		InitialiseGame();
		g_allowCrashPassThrough = 0;
		dbglog("InitialiseGame_hook: original returned successfully");
	} __except(
		(s_initCrashCode = GetExceptionCode(),
		 s_initCrashPtrs = GetExceptionInformation(),
		 EXCEPTION_EXECUTE_HANDLER)
	) {
		g_allowCrashPassThrough = 0;
		if(s_initCrashPtrs && s_initCrashPtrs->ContextRecord){
			CONTEXT *ctx = s_initCrashPtrs->ContextRecord;
			DWORD storeCount = SafeReadableSpan(0xB1F650, sizeof(DWORD)) ? *(DWORD*)0xB1F650 : 0;
			dbglog("InitialiseGame_hook: CRASH in original! code=0x%08X addr=%p",
				s_initCrashCode,
				s_initCrashPtrs->ExceptionRecord ? s_initCrashPtrs->ExceptionRecord->ExceptionAddress : nullptr);
			dbglog("  EAX=%08X EBX=%08X ECX=%08X EDX=%08X", ctx->Eax, ctx->Ebx, ctx->Ecx, ctx->Edx);
			dbglog("  ESI=%08X EDI=%08X EBP=%08X ESP=%08X", ctx->Esi, ctx->Edi, ctx->Ebp, ctx->Esp);
			dbglog("  EIP=%08X vehicleStoreCount=%d (0x%X)", ctx->Eip, storeCount, storeCount);
			if(SafeReadableSpan(ctx->Esp, 8*sizeof(DWORD))){
				DWORD *sp = (DWORD*)ctx->Esp;
				for(int i = 0; i < 8; i++)
					dbglog("  [ESP+%d] = %08X", i*4, sp[i]);
			}else{
				dbglog("  stack dump skipped: ESP=0x%08X not readable", (unsigned)ctx->Esp);
			}
		}else{
			dbglog("InitialiseGame_hook: CRASH in original! code=0x%08X (no exception context)",
				s_initCrashCode);
		}
		dbglog("InitialiseGame_hook: SEH caught crash, game state partial. Continuing...");
	}
	dbglog("InitialiseGame_hook: exiting (call #%d)", initCount);
}

// ---- Hook-site ownership verification (SI8 #5 / #8) ------------------------
// A site is patched only while it still looks like the vanilla code the patch
// was written for. InjectHook() blindly rewrites whatever target sits at a
// call site, so an unverified site double-hooks another module (SilentPatch et
// al.), and a mid-body patch inside a function another module fully replaces
// stops executing without leaving a trace.

// True when [addr, addr+size) is committed readable memory. Used before every
// raw read of game bytes so a drifted address reports a clean skip instead of
// faulting the hook installer (and before stack reads in the SEH handler).
bool SafeReadableSpan(DWORD addr, size_t size)
{
	if(addr == 0 || size == 0 || size > 0x7FFFFFFFu)
		return false;
	DWORD cur = addr;
	DWORD end = addr + (DWORD)size;
	if(end < cur)
		return false;
	while(cur < end){
		MEMORY_BASIC_INFORMATION mbi;
		if(VirtualQuery((const void*)cur, &mbi, sizeof(mbi)) != sizeof(mbi))
			return false;
		if(mbi.State != MEM_COMMIT)
			return false;
		if(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))
			return false;
		// Must actually be readable: PAGE_EXECUTE-only would fault on the read.
		{
			const DWORD prot = mbi.Protect & 0xFF;
			if(prot != PAGE_READONLY && prot != PAGE_READWRITE &&
			   prot != PAGE_WRITECOPY && prot != PAGE_EXECUTE_READ &&
			   prot != PAGE_EXECUTE_READWRITE && prot != PAGE_EXECUTE_WRITECOPY)
				return false;
		}
		DWORD_PTR regionEnd = (DWORD_PTR)mbi.BaseAddress + mbi.RegionSize;
		if(regionEnd <= (DWORD_PTR)cur)
			return false;
		if(regionEnd >= (DWORD_PTR)end)
			break;
		cur = (DWORD)regionEnd;
	}
	return true;
}

// TRUE when addr lies inside gta_sa.exe's mapped image (PE headers of the main
// module - no loader-lock work in DllMain).
bool AddressInGameExe(DWORD addr)
{
	const BYTE *base = (const BYTE*)GetModuleHandleA(NULL);
	if(!base) return false;
	if(!SafeReadableSpan((DWORD)(DWORD_PTR)base, sizeof(IMAGE_DOS_HEADER)))
		return false;
	const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER*)base;
	if(dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
	DWORD_PTR ntAddr = (DWORD_PTR)base + (DWORD)dos->e_lfanew;
	if(ntAddr < (DWORD_PTR)base) return false;
	if(!SafeReadableSpan((DWORD)ntAddr, sizeof(IMAGE_NT_HEADERS)))
		return false;
	const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS*)ntAddr;
	if(nt->Signature != IMAGE_NT_SIGNATURE) return false;
	return addr >= (DWORD)(DWORD_PTR)base &&
	       addr <  (DWORD)((DWORD_PTR)base + nt->OptionalHeader.SizeOfImage);
}

// Verify an E8 relative call site and that its target still lives in the game
// exe. False = another module owns the site (or the opcode drifted).
bool CallSiteOwnedByGameExe(DWORD site, DWORD *outTarget)
{
	if(!SafeReadableSpan(site, 5)){
		if(outTarget) *outTarget = 0;
		return false;
	}
	const BYTE op = *(const BYTE*)site;
	DWORD target = 0;
	if(op == 0xE8)
		target = *(const DWORD*)(site + 1) + site + 5;
	if(outTarget) *outTarget = target;
	return op == 0xE8 && AddressInGameExe(target);
}

// Byte-compare a patch site before writing. On drift log once and skip.
bool VerifySiteBytes(DWORD site, const BYTE *expect, size_t count, const char *tag)
{
	if(!SafeReadableSpan(site, count)){
		if(dbglog_first(tag))
			dbglog("[hooksite] %s: 0x%08X unreadable (%u bytes) - patch SKIPPED",
				tag, (unsigned)site, (unsigned)count);
		return false;
	}
	if(memcmp((const void*)site, expect, count) == 0)
		return true;
	if(dbglog_first(tag)){
		char got[8*3+1] = {};
		for(size_t i = 0; i < count && i < 8; i++)
			snprintf(got + i*3, 4, "%02X ", ((const BYTE*)site)[i]);
		dbglog("[hooksite] %s: 0x%08X drifted (got %s) - patch SKIPPED", tag, (unsigned)site, got);
	}
	return false;
}

// 0x5DA610 prologue audit: normalmap_init() installs a 5-byte E9 at this
// entry. Record the instruction-boundary decode so prologue drift is visible;
// a 5-byte jump must never be placed over a prologue we did not verify.
static void AuditCustomPipeSetupPrologue(void)
{
	if(!dbglog_first("custompipe_prologue"))
		return;
	if(!SafeReadableSpan(0x5DA610, 5)){
		dbglog("[0x5DA610] entry unreadable - prologue audit SKIPPED");
		return;
	}
	const BYTE *p = (const BYTE*)0x5DA610;
	int len = -1;
	if(p[0]==0x56 && p[1]==0x8B && p[2]==0x74 && p[3]==0x24 && p[4]==0x08) len = 5;	// push esi; mov esi,[esp+8]
	else if(p[0]==0x55 && p[1]==0x8B && p[2]==0xEC && p[3]==0x83 && p[4]==0xEC) len = 6;	// push ebp; mov ebp,esp; sub esp,xx
	else if(p[0]==0x55 && p[1]==0x8B && p[2]==0xEC && p[3]==0x81 && p[4]==0xEC) len = 9;	// push ebp; mov ebp,esp; sub esp,xxxx
	dbglog("[0x5DA610] prologue %02X %02X %02X %02X %02X -> %d bytes (%s)",
	       p[0], p[1], p[2], p[3], p[4], len,
	       len >= 5 ? "5-byte hook jump lands on an instruction boundary"
	                : "UNKNOWN prologue - 5-byte hook jump may split an instruction");
}

int
InjectDelayedPatches()
{
	dbglog("InjectDelayedPatches entered");

	findInis();
	dbglog("  numConfigs=%d", numConfigs);
	if(numConfigs == 0)
		readIni(0);
	else
		readIni(1);
	dbglog("  ini loaded");

	// Startup tree-alpha profile: readIniFile only stores config->treeFx; the
	// debug menu pushes it on edit. Apply it once after the INI load so the
	// configured profile holds from the first tree draw (treeWind.cpp maps
	// 0 Off / 1 PC / 2 PC+ / 3 Console to {profile, alphamul}).
	if(config)
		TreeAlpha_SetProfile(config->treeFx);
	dbglog("  treeFx profile=%d", config ? config->treeFx : 0);

	fixingSAMP = ModuleList().Get(L"samp") || ModuleList().Get(L"SAMPGraphicRestore");
	UG_mod = ModuleList().Get(L"Underground_Core");
	if(UG_mod)
		UG_RegisterEventCallback = (void (*)(const char*, UG_EventHook))GetProcAddress(UG_mod, "RegisterEventCallback");

	// Detect MoonLoader — keep hook compatible
	g_hasMoonLoader = (GetModuleHandleA("MoonLoader.asi") != nullptr);
	if(g_hasMoonLoader)
		dbglog("  DETECT: MoonLoader — hooks will be installed immediately");

	// Install all hooks immediately regardless of MoonLoader
	if(UG_RegisterEventCallback){
		dbglog("  UG EVENTS: initposteffects");
		UG_RegisterEventCallback("EVENT_INITPOSTEFFECTS", CPostEffects::Initialise_skygfx);
	}else{
		dbglog("  HOOK: CPostEffects::Initialise -> 0x5BD779");
		InterceptCall(&CPostEffects::Initialise_orig, CPostEffects::Initialise, 0x5BD779);
	}

	// Only hook InitialiseGame if MoonLoader is NOT present
	if(!g_hasMoonLoader){
		dbglog("  HOOK: InitialiseGame -> 0x748CFB (no MoonLoader)");
		InterceptCall(&InitialiseGame, InitialiseGame_hook, 0x748CFB);
	}else{
		dbglog("  SKIP: InitialiseGame (MoonLoader handles this)");
	}

	// Install deferred init immediately (scene render hooks + envmaphooks).
	// Under MoonLoader InitialiseGame_hook never runs, which left Forward+ and
	// the real-time env-map reflections dead. Guarded -> idempotent.
	installDeferredHooks();

	// W10: world zone/territory label layer (data-only registry; config-gated
	// on worldZoneEnable, legacyFaithful forces off). Reads
	// <asipath><worldDataDir>\<pack>\world\*.ini; no engine hooks, no per-frame
	// work, no heap. Idempotent (store reset on every load); disabled path is
	// zero file reads. Release API: WorldZones_Release().
	WorldZones_LoadFromConfig(config, asipath);

	// W04: world asset-override pack loader (metadata only; config-gated on
	// worldAssetPackEnable, legacyFaithful forces off, betaRestoreEnable gates
	// beta packs). Reads <asipath><worldDataDir>\<pack>\pack.ini; no asset
	// bytes loaded, no engine hooks, no per-frame work, no heap.
	if(config != NULL)
		WorldAssets_LoadFromConfig(config, asipath);

	// R04: race core init + hook install entry (config-gated on raceEnable,
	// legacyFaithful forces off). Loads the R01 race data pack via
	// RaceState_LoadFromConfig (one-shot [Race] data load receipt) and
	// installs no game-address hook in R04 (unverified site -> fail-closed).
	if(config != NULL)
		Race_InstallHooks();

	installLCMV2Hooks();

	SpriteFlushShield_InstallHooks();

	// Ped/entity transparency park-restore window (install is byte-verified
	// and skips on mismatch; gated on its lever).
	if(config && config->transparencyEnable)
		Transparency_InstallHooks();

	// 0x5BBF6F / 0x5BBF83 are two `fadd st(0),st(0)` (DC C0) pair sites.
	// Byte-verified before NOPing so a drifted exe is logged and left intact.
	{
		static const BYTE kFloatAddPair[2] = { 0xDC, 0xC0 };	// fadd st(0),st(0)
		int nopApplied = 0;
		if(VerifySiteBytes(0x5BBF6F, kFloatAddPair, sizeof(kFloatAddPair), "site_5BBF6F_nop")){
			Nop(0x5BBF6F, 2);
			nopApplied++;
		}
		if(VerifySiteBytes(0x5BBF83, kFloatAddPair, sizeof(kFloatAddPair), "site_5BBF83_nop")){
			Nop(0x5BBF83, 2);
			nopApplied++;
		}
		dbglog("[nop] 0x5BBF6F/0x5BBF83 fadd-pair nops applied %d/2", nopApplied);
	}

	explicitBuildingPipe = explicitBuildingPipe_tmp;

	// ---- 0x5DA610 coordination (SI8 #5) ----
	// normalmap_init() below REPLACES 0x5DA610 wholesale (PATCH_JUMP) when the
	// rwnormal plugin attaches, so the three mid-body patches that used to sit
	// after this call must be applied FIRST, while the function is still
	// vanilla. Each site is byte-verified: a drifted exe (or a site swallowed
	// by a future hook) logs once instead of silently no-op'ing.
	// 0x5DA610's entry prologue is audited (5/6/9-byte variants) so the 5-byte
	// jump installed by normalmap.cpp stays on an instruction boundary.
	AuditCustomPipeSetupPrologue();
	{
		static const BYTE kFixSeedSite[5]      = { 0xD9, 0x46, 0x48, 0x8B, 0x4C };	// fld [esi+48h]; first 2 bytes of mov ecx,[esp+54h]
		static const BYTE kSaveIntensitySite[5] = { 0x0F, 0xB6, 0x46, 0x44, 0x89 };	// movzx eax,[esi+44h]; first byte of mov [esp+28h],eax
		static const DWORD kVanillaMaterialCb  = 0x5DAC10;	// callback pushed at 0x5DAEC7
		// PATCH_JUMP overwrites 5 bytes, so verify all 5 (the old 3-byte checks
		// could pass while the 5-byte jump clobbered drifted trailing bytes).
		if(VerifySiteBytes(0x5DADB7, kFixSeedSite, sizeof(kFixSeedSite), "site_5DADB7_fixSeed"))
			InjectHook(0x5DADB7, fixSeed, PATCH_JUMP);
		if(VerifySiteBytes(0x5DAE61, kSaveIntensitySite, sizeof(kSaveIntensitySite), "site_5DAE61_saveIntensity"))
			InjectHook(0x5DAE61, saveIntensity, PATCH_JUMP);
		if(VerifySiteBytes(0x5DAEC8, (const BYTE*)&kVanillaMaterialCb, sizeof(kVanillaMaterialCb), "site_5DAEC8_setTextureAndColor"))
			Patch(0x5DAEC8, setTextureAndColor);
	}

	dbglog("  HOOK: normalmap_init()");
	normalmap_init();

	if(iCanHasbuildingPipe){
		dbglog("  HOOK: hookBuildingPipe()");
		hookBuildingPipe();
	}
	if(iCanHasvehiclePipe){
		dbglog("  HOOK: hookVehiclePipe()");
		hookVehiclePipe();
	}

	InjectHook(0x5E675E, &FX::GetFxQuality_ped);
	InjectHook(0x5E676D, &FX::GetFxQuality_ped);
	InjectHook(0x706BC4, &FX::GetFxQuality_ped);
	InjectHook(0x706BD3, &FX::GetFxQuality_ped);
	InjectHook(0x7113B8, &FX::GetFxQuality_stencil);
	InjectHook(0x711D95, &FX::GetFxQuality_stencil);
	InjectHook(0x70F9B8, &FX::GetFxQuality_stencil);

	if(fixPcCarLight){
		// Verified mov-dword immediates: 0.25f on the first three, 0.75f on
		// the next three; zeroing the immediate removes the PC light-mute.
		static const BYTE kMuteQuarter[4] = { 0x00, 0x00, 0x80, 0x3E };	// 0.25f
		static const BYTE kMuteThreeQuarter[4] = { 0x00, 0x00, 0x40, 0x3F };	// 0.75f
		static const DWORD kMuteQuarterSites[3] = { 0x5D88D1, 0x5D88DB, 0x5D88E5 };
		static const DWORD kMuteThreeQuarterSites[3] = { 0x5D88F9, 0x5D8903, 0x5D890D };
		int mutePatched = 0;
		for(int i = 0; i < 3; i++){
			if(VerifySiteBytes(kMuteQuarterSites[i] + 6, kMuteQuarter, sizeof(kMuteQuarter), "site_fixPcCarLight_quarter")){
				Patch<uint>(kMuteQuarterSites[i] + 6, 0);
				mutePatched++;
			}
		}
		for(int i = 0; i < 3; i++){
			if(VerifySiteBytes(kMuteThreeQuarterSites[i] + 6, kMuteThreeQuarter, sizeof(kMuteThreeQuarter), "site_fixPcCarLight_threequarter")){
				Patch<uint>(kMuteThreeQuarterSites[i] + 6, 0);
				mutePatched++;
			}
		}
		dbglog("[fixPcCarLight] mute immediates patched %d/6", mutePatched);
	}

	if(disableClouds) InjectHook(0x714145, 0x71422A, PATCH_JUMP);
	// CClouds::Render: wrap BOTH call sites (the mirror-skipping one at
	// 0x53DFA0 and the plain one at 0x53DCA2) with the render-state hygiene
	// hook — see CClouds__Render_hygiene for the inherited-state analysis.
	// InterceptCall keeps the original target in CClouds__Render_orig, so
	// cloudRenderFix=0 simply passes straight through.
	InterceptCall(&CClouds__Render_orig, CClouds__Render_hygiene, 0x53DCA2);
	InterceptCall(&CClouds__Render_orig, CClouds__Render_hygiene, 0x53DFA0);
	dbglog("  HOOK: CClouds::Render hygiene -> 0x53DCA2, 0x53DFA0");
	// The 28-quad Im3D cloud layer (CClouds::RenderBottomFromHeight, 0x7154B0)
	// precedes the sprite textbook flush and draws before consensus can repair a
	// leaked SELECTARG2(DIFFUSE) stage-0 combine -> flat pale-blue cloud
	// rectangles. Restore canonical stage-0 before the original runs.
	InterceptCall(&CClouds__RenderBottomFromHeight_orig, CClouds__RenderBottomFromHeight_hygiene, 0x53E121);
	dbglog("  HOOK: CClouds::RenderBottomFromHeight hygiene -> 0x53E121");
	if(disableGamma) InjectHook(0x74721C, 0x7472F3, PATCH_JUMP);
	if(iCanHasNeoDrops) hookWaterDrops();
	if(iCanHasSunGlare) InjectHook(0x6ABCFD, doglare, PATCH_JUMP);

	if(transparentLockon > 0){
		InjectHook(0x742E33, 0x742EC1, PATCH_JUMP);
		InjectHook(0x742FE0, 0x743085, PATCH_JUMP);
	}

	// Legacy shadow fixes (13 decal z-offset sites, 2 shadow-begin intercepts,
	// 0x8CD4F0 near-plane multiplier) live in shadows.cpp now; mode-gated on
	// Shadows_LegacyActive() and called here at the old inline position.
	Shadows_InstallLegacyFixes();

	if(privateHooks){
		static const char *loadsc0 = "loadsc0";
		static const BYTE kLoadscPush[5] = { 0x68, 0xD8, 0x6C, 0x86, 0x00 };	// push 0x866CD8
		// Vanilla bytes of the 0x748AA8..0x748AE7 block (63 bytes) that is
		// NOP'd away; byte-verified so a drifted/other-modded block is left
		// intact and reported instead of being overwritten blindly.
		static const BYTE kPrivateHookBlock[63] = {
			0x53, 0x57, 0xE8, 0x01, 0x76, 0xE4, 0xFF, 0x57, 0x57, 0xE8, 0xFA, 0x77,
			0xE4, 0xFF, 0xE8, 0xA5, 0x7D, 0xE4, 0xFF, 0xE8, 0xD0, 0x7E, 0xE4, 0xFF,
			0x53, 0xE8, 0x4A, 0x74, 0xE4, 0xFF, 0x57, 0x57, 0xE8, 0xE3, 0x75, 0xE4,
			0xFF, 0x57, 0x57, 0xE8, 0xDC, 0x77, 0xE4, 0xFF, 0xE8, 0x87, 0x7D, 0xE4,
			0xFF, 0xE8, 0xB2, 0x7E, 0xE4, 0xFF, 0x53, 0xE8, 0x2C, 0x74, 0xE4, 0xFF,
			0x83, 0xC4, 0x28
		};
		int loadscApplied = 0, blockApplied = 0;
		if(VerifySiteBytes(0x5901BD, kLoadscPush, sizeof(kLoadscPush), "site_5901BD_loadsc")){
			Patch(0x5901BD + 1, loadsc0);
			loadscApplied = 1;
		}
		if(VerifySiteBytes(0x748AA8, kPrivateHookBlock, sizeof(kPrivateHookBlock), "site_748AA8_block")){
			Nop(0x748AA8, 0x748AE7-0x748AA8);
			blockApplied = 1;
		}
		dbglog("[privateHooks] loadsc=%d blockNop=%d", loadscApplied, blockApplied);
	}

	// Inject SkyGFX settings into native pause menu
	// DISABLED: conflicts with MoonLoader's D3D9 hook (d3dhook::originalD3DDevice9 assertion)
	// menu_inject_init();

	// Water pipe hooks � intercept CWaterLevel::RenderAndEmptyRenderBuffer
	// at all four call sites to inject custom water rendering.
	// F20 (docs/reports/legacy-faithful-plan.md §2.2): under legacyFaithful
	// skip the four InterceptCall installs so the game calls the vanilla
	// CWaterLevel::RenderAndEmptyRenderBuffer (0x6E7680) directly. The
	// waterPipe_init call is kept (it only resets flags and emits the
	// one-shot LegacyFaithful_water receipt).
	waterPipe_init();
	if(config && config->legacyFaithful){
		dbglog("  HOOK: WaterLevel ::RenderAndEmptyRenderBuffer skipped (legacyFaithful=1, vanilla 0x6E7680)");
	}else{
		dbglog("  HOOK: WaterLevel ::RenderAndEmptyRenderBuffer (4 sites)");
		InterceptCall(&CWaterLevel__RenderAndEmptyRenderBuffer, CWaterLevel__RenderAndEmptyRenderBuffer_hook, 0x6E8790);
		InterceptCall(&CWaterLevel__RenderAndEmptyRenderBuffer, CWaterLevel__RenderAndEmptyRenderBuffer_hook, 0x6E8EF1);
		InterceptCall(&CWaterLevel__RenderAndEmptyRenderBuffer, CWaterLevel__RenderAndEmptyRenderBuffer_hook, 0x6E91E4);
		InterceptCall(&CWaterLevel__RenderAndEmptyRenderBuffer, CWaterLevel__RenderAndEmptyRenderBuffer_hook, 0x6E9963);
	}

	if(config && config->treeWind){
		dbglog("  HOOK: TreeWind ::ModifyMatrixForTreeInWind (0x534E90)");
		InjectHook(0x534E90, TreeWind_ModifyMatrixForTreeInWind, PATCH_JUMP);
	}

	// moon mask (gated on its lever). Must run AFTER readIni above: before the
	// INI load configs[0] is zero-initialised, so the gate always read 0 and the
	// hook never installed. The runtime body re-checks the flag.
	if(config && config->moonMaskAlpha){
		dbglog("  HOOK: moon mask -> 0x713C4C");
		InjectHook(0x713C4C, renderMoonMask, PATCH_JUMP);
	}

	extern void NativeMenu_Install(void);
	NativeMenu_Install();
	extern void RadarHooks_Install(void);
	RadarHooks_Install();
	installMenu();
	dbglog("=== InjectDelayedPatches complete ===");
	return FALSE;
}
