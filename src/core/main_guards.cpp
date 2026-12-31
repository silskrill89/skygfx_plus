// main_guards.cpp - role "guards", split out of main.cpp.
// Function bodies unchanged; only file placement and, where a symbol
// crosses a TU, its linkage changed. Shared declarations:
// main_internal.h.
#include "main_internal.h"

// ---- [G1Guard] receipts -----------------------------------------------------
// Hit receipts for the guarded read sites. Called from the naked guards only on
// the NULL/invalid branch, so the non-NULL path stays instruction-for-instruction
// identical to the vanilla code. Throttled: a repeated NULL window message must
// not flood the log. Each helper preserves the globals at the moment of the hit
// so a run answers "which global is NULL" and "did the guard fire".
extern "C" void G1Guard_HitMedia(void)
{
	if(dbglog_throttle("G1Guard_hit_media"))
		dbglog("[G1Guard] hit addr=0xC920D8 site=0x7480D6 pvMediaControl=%p [0xC17054]=%p",
		       *(void**)0xC920D8, *(void**)0xC17054);
}

extern "C" void G1Guard_HitAlreadyRunning(void)
{
	if(dbglog_throttle("G1Guard_hit_already"))
		dbglog("[G1Guard] hit addr=0xC17054 site=0x746924 [0xC17054]=%p [0xC920D8]=%p",
		       *(void**)0xC17054, *(void**)0xC920D8);
}

extern "C" void G1Guard_HitWindowStruct(void)
{
	if(dbglog_throttle("G1Guard_hit_ws"))
		dbglog("[G1Guard] hit addr=0xC17054 site=0x746960 [0xC17054]=%p [0xC920D8]=%p",
		       *(void**)0xC17054, *(void**)0xC920D8);
}

extern "C" void G1Guard_HitWindowDestroy(void)
{
	if(dbglog_throttle("G1Guard_hit_wd"))
		dbglog("[G1Guard] hit addr=0xC17054 site=0x748E87 [0xC17054]=%p [0xC920D8]=%p",
		       *(void**)0xC17054, *(void**)0xC920D8);
}

// Per-site install latches, read by InstallG1Guards() for the one consolidated
// [G1Guard] install line emitted right after all five installs ran.
static volatile LONG g_g1MediaOk = 0;
static volatile LONG g_g1AlreadyOk = 0;
static volatile LONG g_g1SeedOk = 0;
static volatile LONG g_g1WindowStructOk = 0;
static volatile LONG g_g1WindowDestroyOk = 0;

// ---- WM_ACTIVATEAPP media-control NULL guard (0x7480D6) --------------------
// The vanilla handler dereferences pvMediaControl without a NULL check:
//
//   0x7480D0  0F 85 A8 00 00 00   jne 0x74817E
//   0x7480D6  A1 D8 20 C9 00      mov eax,[0xC920D8]   ; pvMediaControl
//   0x7480DB  8B 08               mov ecx,[eax]        ; <-- crash when NULL
//   0x7480DD  8D 54 24 5C         lea edx,[esp+0x5C]
//   0x7480E1  52                  push edx
//   0x7480E2  6A 0A               push 0xA
//   0x7480E4  50                  push eax
//   0x7480E5  FF 51 28            call [ecx+0x28]      ; GetState
//   0x7480E8  66 85 F6            test si,si
//   0x7480EB  75 35               jne 0x748122
//   0x7480ED  39 7C 24 5C         cmp [esp+0x5C],edi   ; state == 2?
//   0x7480F1  0F 85 87 00 00 00   jne 0x74817E
//
// Bytes verified in gta_sa.exe v1.0 US (base 0x400000, no ASLR): 0x7480D6
// holds A1 D8 20 C9 00 and 0x7480E5 holds FF 51 28. The WndProc guard only
// protects the message path while our subclass is the window proc; the 15:06
// dump (0x746929, already-running instance) hit the class at 0x7480DB again.
// Patch the game code itself: when pvMediaControl is NULL, leave the state
// local at 0 and resume after the call (0x7480E8); otherwise replay the
// original instructions and enter the call at 0x7480E5 unchanged.
static void __declspec(naked) MediaControl_GetStateNullGuard(void)
{
	__asm {
		mov		eax, 0C920D8h				// 0x7480D6: &pvMediaControl
		mov		eax, dword ptr [eax]		// pvMediaControl
		test	eax, eax
		jz		mediaControlNull
		mov		ecx, dword ptr [eax]		// 0x7480DB: vtable
		lea		edx, [esp + 0x5C]			// 0x7480DD: state out
		push	edx
		push	0x0A
		push	eax
		mov		edx, 0x7480E5				// call [ecx+0x28], returns to 0x7480E8
		jmp		edx
	mediaControlNull:
		pushad
		pushfd
		call	G1Guard_HitMedia		// receipt (throttled); preserves all regs/flags
		popfd
		popad
		mov		dword ptr [esp + 0x5C], 0	// state 0, as if GetState returned 0
		mov		edx, 0x7480E8
		jmp		edx
	}
}

void InstallMediaControlNullGuard(void)
{
	static bool installed = false;
	if(installed) return;
	static const BYTE kMediaControlLoad[5] = { 0xA1, 0xD8, 0x20, 0xC9, 0x00 };	// 0x7480D6: mov eax,[0xC920D8]
	static const BYTE kGetStateCall[3]     = { 0xFF, 0x51, 0x28 };				// 0x7480E5: call [ecx+0x28]
	if(!VerifySiteBytes(0x7480D6, kMediaControlLoad, sizeof(kMediaControlLoad), "site_7480D6_mediaControlLoad")){
		dbglog("[G1Guard] install FAILED site=0x7480D6 (bytes drifted)");
		return;
	}
	if(!VerifySiteBytes(0x7480E5, kGetStateCall, sizeof(kGetStateCall), "site_7480E5_mediaControlGetState")){
		dbglog("[G1Guard] install FAILED site=0x7480E5 (bytes drifted)");
		return;
	}
	InjectHook(0x7480D6, MediaControl_GetStateNullGuard, PATCH_JUMP);
	installed = true;
	g_g1MediaOk = 1;
	dbglog("  HOOK: media-control NULL guard -> 0x7480D6 (skip GetState when pvMediaControl==NULL)");
}

// ---- Already-running instance NULL guard (0x746924) ------------------------
// WinMain's single-instance check (CreateMutexA -> GetLastError()==0xB7 ->
// focus the existing window) dereferences the window handle holder without a
// NULL check when FindWindowA already failed:
//
//   0x7468EC  FF 15 2C 81 85 00   call [0x85812C]        ; CreateMutexA
//   0x7468F2  FF 15 94 80 85 00   call [0x858094]        ; GetLastError
//   0x7468F8  3D B7 00 00 00      cmp eax,0xB7           ; ERROR_ALREADY_EXISTS
//   0x7468FD  75 39               jne 0x746938           ; not running -> return 0
//   0x7468FF  8B 0D 40 70 C1 00   mov ecx,[0xC17040]
//   0x746905  8B 15 24 62 8D 00   mov edx,[0x8D6224]
//   0x74690B  51                  push ecx
//   0x74690C  52                  push edx
//   0x74690D  FF 15 B4 82 85 00   call [0x8582B4]        ; FindWindowA
//   0x746913  85 C0               test eax,eax
//   0x746915  74 0D               je 0x746924            ; no window found
//   0x746917  50                  push eax
//   0x746918  FF 15 B8 82 85 00   call [0x8582B8]        ; SetForegroundWindow
//   0x74691E  B8 01 00 00 00      mov eax,1
//   0x746923  C3                  ret
//   0x746924  A1 54 70 C1 00      mov eax,[0xC17054]     ; <-- hook site
//   0x746929  8B 08               mov ecx,[eax]          ; <-- crash when NULL
//   0x74692B  51                  push ecx
//   0x74692C  FF 15 B8 82 85 00   call [0x8582B8]        ; SetForegroundWindow
//   0x746932  B8 01 00 00 00      mov eax,1
//   0x746937  C3                  ret
//   0x746938  33 C0               xor eax,eax
//   0x74693A  C3                  ret
//
// Bytes verified in gta_sa.exe v1.0 US (base 0x400000, no ASLR): 0x746924
// holds A1 54 70 C1 00 - one whole instruction - and the only reference into
// it is the short je at 0x746915, which targets the instruction start. When
// the holder is NULL, skip the focus block and keep the path's original return
// value (1 = already running, at 0x746932 - the mutex does exist, so claiming
// "not running" would lie); otherwise replay the load and re-enter at 0x746929
// with the vanilla deref/push/call untouched.
static void __declspec(naked) AlreadyRunning_FocusWindowNullGuard(void)
{
	__asm {
		mov		eax, 0C17054h				// 0x746924: &window handle holder
		mov		eax, dword ptr [eax]		// 0x746924: holder
		test	eax, eax
		jz		alreadyRunningNoWindow
		mov		edx, 0x746929				// replay load -> vanilla deref/push/call
		jmp		edx
	alreadyRunningNoWindow:
		pushad
		pushfd
		call	G1Guard_HitAlreadyRunning	// receipt (throttled); preserves all regs/flags
		popfd
		popad
		mov		edx, 0x746932				// skip focus block; keep return 1
		jmp		edx
	}
}

void InstallAlreadyRunningNullGuard(void)
{
	static bool installed = false;
	if(installed) return;
	static const BYTE kWindowHandleLoad[5] = { 0xA1, 0x54, 0x70, 0xC1, 0x00 };	// 0x746924: mov eax,[0xC17054]
	if(!VerifySiteBytes(0x746924, kWindowHandleLoad, sizeof(kWindowHandleLoad), "site_746924_windowHandleLoad")){
		dbglog("[G1Guard] install FAILED site=0x746924 (bytes drifted)");
		return;
	}
	InjectHook(0x746924, AlreadyRunning_FocusWindowNullGuard, PATCH_JUMP);
	installed = true;
	g_g1AlreadyOk = 1;
	dbglog("  HOOK: already-running NULL guard -> 0x746924 (skip SetForegroundWindow when [0xC17054]==NULL)");
}

// ---- 0xC17054 seed: close the whole NULL family at the root ----------------
// [0xC17054] is a pointer to the game's static window struct (0xC8CF88, .data).
// capstone over the full .text (base 0x400000) finds exactly 72 references to
// the global, one of them a writer:
//
//   0x747461  C7 05 54 70 C1 00 88 CF C8 00   mov dword ptr [0xC17054], 0xC8CF88
//
// and no site ever resets it. The struct is static, never freed. Before
// 0x747461 executes the global is NULL (BSS) and all 46 earlier load sites
// fault on their first dereference (READ@0: 0x746929, 0x7480DB) - none of them
// checks the pointer first. Seeding the global with the game's own value at
// DLL load makes those sites read zeroed struct fields instead of faulting;
// the game's own store at 0x747461 is then a no-op. Post-init sites cannot see
// an invalid global at all, so this one write covers the entire family.
void InstallWindowPtrSeed(void)
{
	static bool installed = false;
	if(installed) return;
	// 0x747461: mov dword ptr [0xC17054], 0xC8CF88 (the game's initialiser)
	static const BYTE kWindowPtrInit[10] = { 0xC7, 0x05, 0x54, 0x70, 0xC1, 0x00, 0x88, 0xCF, 0xC8, 0x00 };
	if(!VerifySiteBytes(0x747461, kWindowPtrInit, sizeof(kWindowPtrInit), "site_747461_windowPtrInit")){
		dbglog("[G1Guard] install FAILED site=0x747461 (bytes drifted)");
		return;
	}
	DWORD *windowPtr = (DWORD*)0xC17054;
	if(*windowPtr != 0){
		// Already initialised by the game (or another loader): never override a
		// live pointer. The [0xC17054] family is non-NULL, so the seed's job is
		// done; latch so repeated calls stay idempotent.
		installed = true;
		g_g1SeedOk = 1;
		dbglog("  SEED: [0xC17054] already non-NULL (%p) - seed not needed", (void*)*windowPtr);
		return;
	}
	*windowPtr = 0xC8CF88;
	installed = true;
	g_g1SeedOk = 1;
	dbglog("  SEED: [0xC17054] = 0xC8CF88 (window struct pre-initialised; NULL family closed)");
}

// ---- Window-struct guard at 0x746960 ---------------------------------------
//   0x746960  A1 54 70 C1 00   mov eax,[0xC17054]
//   0x746965  8B 48 18         mov ecx,[eax+0x18]   ; <-- READ@0x18 when NULL
//   0x746968  83 C0 18         add eax,0x18
//   0x74696B  85 C9            test ecx,ecx
//   0x74696D  75 1F            jne 0x74698E         ; xor eax,eax; ret
//   0x74696F  ... module-lookup block (5 pushes, call [0x858068]) ...
//   0x74698A  85 C0            test eax,eax
//   0x74698C  7C 02            jl 0x746990          ; ret
//   0x74698E  33 C0            xor eax,eax
//   0x746990  C3               ret
// Every path returns 0, so the invalid-handle path can return 0 directly.
static void __declspec(naked) WindowStruct_746960_NullGuard(void)
{
	__asm {
		mov		eax, 0C17054h
		mov		eax, dword ptr [eax]
		cmp		eax, 10000h					// NULL / small sentinel
		jbe		windowStructBad
		cmp		eax, 0FFFFFFFFh				// -1 sentinel
		je		windowStructBad
		mov		ecx, dword ptr [eax + 18h]	// 0x746965
		add		eax, 18h					// 0x746968
		mov		edx, 74696Bh
		jmp		edx
	windowStructBad:
		pushad
		pushfd
		call	G1Guard_HitWindowStruct	// receipt (throttled); preserves all regs/flags
		popfd
		popad
		xor		eax, eax					// 0x74698E
		ret
	}
}

void InstallWindowStructGuard_746960(void)
{
	static bool installed = false;
	if(installed) return;
	static const BYTE kWindowStructLoad[5] = { 0xA1, 0x54, 0x70, 0xC1, 0x00 };	// 0x746960: mov eax,[0xC17054]
	if(!VerifySiteBytes(0x746960, kWindowStructLoad, sizeof(kWindowStructLoad), "site_746960_windowStructLoad")){
		dbglog("[G1Guard] install FAILED site=0x746960 (bytes drifted)");
		return;
	}
	InjectHook(0x746960, WindowStruct_746960_NullGuard, PATCH_JUMP);
	installed = true;
	g_g1WindowStructOk = 1;
	dbglog("  HOOK: window-struct NULL guard -> 0x746960 (return 0 when [0xC17054] invalid)");
}

// ---- Window destroy guard at 0x748E87 --------------------------------------
//   0x748E87  8B 15 54 70 C1 00  mov edx,[0xC17054]
//   0x748E8D  8B 02              mov eax,[edx]        ; hwnd
//   0x748E8F  83 C4 08           add esp,8
//   0x748E92  50                 push eax
//   0x748E93  FF 15 70 82 85 00  call [0x858270]     ; DestroyWindow
//   0x748E99  53                 push ebx             ; continuation
// DestroyWindow is void-safe for a bad hwnd, but the struct load and the
// [edx] deref are not: invalid handle -> READ@0 / READ@0xFFFFFFFF. The guard
// skips load+deref+call (keeping the add esp,8 stack balance) when either the
// struct pointer or the hwnd is NULL / small / -1.
static void __declspec(naked) WindowDestroy_748E87_NullGuard(void)
{
	__asm {
		mov		edx, 0C17054h
		mov		edx, dword ptr [edx]
		cmp		edx, 10000h
		jbe		windowDestroySkip
		cmp		edx, 0FFFFFFFFh
		je		windowDestroySkip
		mov		eax, dword ptr [edx]			// 0x748E8D: hwnd
		cmp		eax, 10000h
		jbe		windowDestroySkip
		cmp		eax, 0FFFFFFFFh
		je		windowDestroySkip
		add		esp, 8						// 0x748E8F
		push	eax
		mov		edx, 748E93h
		jmp		edx
	windowDestroySkip:
		pushad
		pushfd
		call	G1Guard_HitWindowDestroy	// receipt (throttled); preserves all regs/flags
		popfd
		popad
		add		esp, 8
		mov		edx, 748E99h
		jmp		edx
	}
}

void InstallWindowDestroyGuard_748E87(void)
{
	static bool installed = false;
	if(installed) return;
	static const BYTE kWindowDestroyLoad[6] = { 0x8B, 0x15, 0x54, 0x70, 0xC1, 0x00 };	// 0x748E87: mov edx,[0xC17054]
	if(!VerifySiteBytes(0x748E87, kWindowDestroyLoad, sizeof(kWindowDestroyLoad), "site_748E87_windowDestroyLoad")){
		dbglog("[G1Guard] install FAILED site=0x748E87 (bytes drifted)");
		return;
	}
	InjectHook(0x748E87, WindowDestroy_748E87_NullGuard, PATCH_JUMP);
	installed = true;
	g_g1WindowDestroyOk = 1;
	dbglog("  HOOK: window destroy guard -> 0x748E87 (skip DestroyWindow when [0xC17054]/hwnd invalid)");
}

// ---- G1 consolidated install entry + receipt --------------------------------
// Single unconditional entry for the normal init path (DllMain PROCESS_ATTACH).
// Runs all five G1 installs in order and emits exactly one [G1Guard] line per
// process. Never gated on config, device, window, or game state: the crash
// sites run in WinMain before CGame::Initialise and before the D3D device.
void InstallG1Guards(void)
{
	InstallMediaControlNullGuard();
	InstallAlreadyRunningNullGuard();
	InstallWindowPtrSeed();
	InstallWindowStructGuard_746960();
	InstallWindowDestroyGuard_748E87();

	if(g_g1MediaOk && g_g1AlreadyOk && g_g1SeedOk && g_g1WindowStructOk && g_g1WindowDestroyOk){
		dbglog("[G1Guard] install ok media=1 always=1 seed=1 ws=1 wd=1 (0xC920D8=%p 0xC17054=%p)",
		       *(void**)0xC920D8, *(void**)0xC17054);
	}else{
		dbglog("[G1Guard] install FAILED media=%ld always=%ld seed=%ld ws=%ld wd=%ld (see FAILED lines above)",
		       g_g1MediaOk, g_g1AlreadyOk, g_g1SeedOk, g_g1WindowStructOk, g_g1WindowDestroyOk);
	}
}
