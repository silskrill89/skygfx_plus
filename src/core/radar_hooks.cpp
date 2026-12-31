#include "main_internal.h"
#include <windows.h>

// P3/U7: GTA V-style square radar (HUD-only) when ui_preset=="V".
// Hook 1: CRadar::DrawRadarMask @ 0x585700 (SA 1.0 US). Byte-verified at
// install; on mismatch the hook is not installed (vanilla untouched).
//
// Original DrawRadarMask: sets render states, draws 4 quarter-circle TRIFANs
// (masking the corners outside the radar disc) using CSprite2d::SetMaskVertices,
// restores ALPHATESTFUNCTIONGREATER. The mask works purely as a depth pre-pass:
// DrawRadarMap sets ZTEST on / ZWRITE off, and DrawRadarSection's 9 square
// map tiles are clipped geometrically to the [-1,1] square only, so the round
// shape comes from the depth mask. For a square radar we skip the mask
// entirely (no depth writes) -> the full square map stays visible; DrawRadarMap
// uploads its own states immediately after.
//
// Hook 2: CRadar::DrawMap @ 0x586B00 (tail-jumps to DrawRadarMap 0x586880).
// Vanilla gates the map on `!CGame::currArea && areaCode==NORMAL_WORLD &&
// m_nRadarMode!=1` (exe 0x586d1c: mov eax,[0xb72914]; test eax,eax; jnz skip).
// Inside an interior DrawRadarMap is never called, so the HUD shows only the
// ring + blips (blank radar, 2026-12-25 23:04 screenshot run). For V mode we
// re-issue DrawRadarMap ourselves after the original returns when currArea!=0
// (bounded by the same blips-only/menu-map guards).
//
// Lifetime: two RWX trampolines (process lifetime, never freed) + two detours
// (6 bytes mask, 8 bytes drawmap with one relocated rel32 call). No per-frame
// heap. No per-frame logging (change-only receipts).

static void* g_radarMaskTramp = NULL;
static DWORD g_radarMaskTrampAddr = 0;
static bool  g_radarHookInstalled = false;
static int   g_radarSquareModeLast = -1; // -1 unknown, 0 off, 1 on
static void* g_drawMapTramp = NULL;
static bool  g_drawMapHookInstalled = false;
static int   g_radarInteriorModeLast = 0; // 0 off, 1 interior map drawn

static const DWORD kDrawRadarMaskSite = 0x585700;
static const DWORD kDrawRadarMaskResume = 0x585700 + 6; // instruction boundary after `and esp,-8; sub esp,0x6C` prefix
static const BYTE  kDrawRadarMaskPrologue[6] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8 };

static const DWORD kDrawMapSite = 0x586B00;
static const DWORD kDrawMapResume = 0x586B00 + 8; // `sub esp,0x34` (3) + `call rel32` (5)
static const BYTE  kDrawMapPrologue[8] = { 0x83, 0xEC, 0x34, 0xE8, 0x68, 0xCB, 0xFF, 0xFF };
static const DWORD kDrawRadarMapFn = 0x586880; // CRadar::DrawRadarMap
static const DWORD kRadarModeAddr = 0xBA676C; // FrontEndMenuManager.m_nRadarMode
static const DWORD kCurrAreaAddr = 0xB72914; // CGame::currArea (0 = normal world)

static bool
RadarHooks_VerifyPrologue(void)
{
	// Primary gate (fail closed). VerifySiteBytes logs drift/unreadable.
	return VerifySiteBytes(kDrawRadarMaskSite, kDrawRadarMaskPrologue, 6, "DrawRadarMask");
}

static bool
SafeWriteBytesLocal(DWORD dst, const void* src, size_t size)
{
	if(!SafeReadableSpan(dst, size) || src == NULL || size == 0)
		return false;
	DWORD oldProt = 0;
	if(!VirtualProtect((void*)dst, size, PAGE_EXECUTE_READWRITE, &oldProt))
		return false;
	memcpy((void*)dst, src, size);
	DWORD tmp = 0;
	VirtualProtect((void*)dst, size, oldProt, &tmp);
	FlushInstructionCache(GetCurrentProcess(), (void*)dst, size);
	return true;
}

// --- C-6: rel32 range guard (fail closed) ---------------------------------
// Every E8/E9 displacement we synthesize is a signed 32-bit offset from the
// end of the instruction. Compute deltas in 64-bit and refuse anything that
// does not fit INT32: an out-of-range delta means the encoded target is not
// the intended one under any non-wrapping reading, and the 64-bit form also
// keeps the 8-byte call relocation free of signed-overflow UB. On refusal we
// free the trampoline / skip the detour and let the installer emit one
// bounded receipt; the site is left untouched (vanilla behavior kept).
static bool
Rel32FitsI32(__int64 delta)
{
	return delta >= -2147483648LL && delta <= 2147483647LL;
}

// Reason for the last Build*/Install* failure. Install-time only (set/read a
// handful of times at boot), never per-frame. NULL = unset.
static const char* g_hookFailReason = NULL;

static void*
BuildTrampoline6(DWORD src, DWORD resume)
{
	// Trampoline: stolen 6 bytes + E9 rel32 back to resume.
	BYTE* tramp = (BYTE*)VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if(tramp == NULL){
		g_hookFailReason = "trampoline_alloc_failed";
		return NULL;
	}
	__int64 backDelta = (__int64)resume - ((__int64)(uintptr_t)tramp + 6 + 5);
	if(!Rel32FitsI32(backDelta)){
		VirtualFree(tramp, 0, MEM_RELEASE);
		g_hookFailReason = "rel32_out_of_range";
		return NULL;
	}
	memcpy(tramp, (const void*)src, 6);
	tramp[6] = 0xE9;
	DWORD relBack = (DWORD)backDelta;
	memcpy(tramp + 7, &relBack, 4);
	FlushInstructionCache(GetCurrentProcess(), tramp, 16);
	return (void*)tramp;
}

static bool
InstallDetour6(DWORD site, void* hookFn)
{
	// 6-byte detour: E9 rel32 + 90 (NOP pad). Instruction-boundary safe at 0x585700.
	__int64 fwdDelta = (__int64)(uintptr_t)hookFn - ((__int64)site + 5);
	if(!Rel32FitsI32(fwdDelta)){
		g_hookFailReason = "rel32_out_of_range";
		return false;
	}
	BYTE patch[6];
	patch[0] = 0xE9;
	DWORD rel = (DWORD)fwdDelta;
	memcpy(patch + 1, &rel, 4);
	patch[5] = 0x90;
	if(!SafeWriteBytesLocal(site, patch, 6)){
		g_hookFailReason = "detour_write_failed";
		return false;
	}
	return true;
}

static void*
BuildTrampoline5(DWORD src, DWORD resume)
{
	// Trampoline: stolen 5 bytes + E9 rel32 back to resume.
	BYTE* tramp = (BYTE*)VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if(tramp == NULL){
		g_hookFailReason = "trampoline_alloc_failed";
		return NULL;
	}
	__int64 backDelta = (__int64)resume - ((__int64)(uintptr_t)tramp + 5 + 5);
	if(!Rel32FitsI32(backDelta)){
		VirtualFree(tramp, 0, MEM_RELEASE);
		g_hookFailReason = "rel32_out_of_range";
		return NULL;
	}
	memcpy(tramp, (const void*)src, 5);
	tramp[5] = 0xE9;
	DWORD relBack = (DWORD)backDelta;
	memcpy(tramp + 6, &relBack, 4);
	FlushInstructionCache(GetCurrentProcess(), tramp, 16);
	return (void*)tramp;
}

static bool
InstallDetour5(DWORD site, void* hookFn)
{
	// 5-byte detour: E9 rel32.
	__int64 fwdDelta = (__int64)(uintptr_t)hookFn - ((__int64)site + 5);
	if(!Rel32FitsI32(fwdDelta)){
		g_hookFailReason = "rel32_out_of_range";
		return false;
	}
	BYTE patch[5];
	patch[0] = 0xE9;
	DWORD rel = (DWORD)fwdDelta;
	memcpy(patch + 1, &rel, 4);
	if(!SafeWriteBytesLocal(site, patch, 5)){
		g_hookFailReason = "detour_write_failed";
		return false;
	}
	return true;
}

static void*
BuildTrampoline8RelocCall(DWORD src, DWORD resume)
{
	// Stolen 8 bytes: `sub esp,0x34` (3) + `call rel32` (5). The E8 displacement
	// is rebased onto the trampoline (call end = tramp+8), then E9 back to
	// resume. Both the call relocation and the back-jump are range-checked in
	// 64-bit (C-6): an out-of-range pair frees the trampoline and fails closed.
	BYTE* tramp = (BYTE*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if(tramp == NULL){
		g_hookFailReason = "trampoline_alloc_failed";
		return NULL;
	}
	memcpy(tramp, (const void*)src, 8);
	if(tramp[3] != 0xE8){
		VirtualFree(tramp, 0, MEM_RELEASE);
		g_hookFailReason = "stolen_bytes_drift";
		return NULL;
	}
	int oldRel = 0;
	memcpy(&oldRel, (const void*)(src + 4), 4);
	__int64 callDelta = (__int64)src - (__int64)(uintptr_t)tramp;
	__int64 newRel64 = (__int64)oldRel + callDelta;
	if(!Rel32FitsI32(callDelta) || !Rel32FitsI32(newRel64)){
		VirtualFree(tramp, 0, MEM_RELEASE);
		g_hookFailReason = "rel32_out_of_range";
		return NULL;
	}
	__int64 backDelta = (__int64)resume - ((__int64)(uintptr_t)tramp + 8 + 5);
	if(!Rel32FitsI32(backDelta)){
		VirtualFree(tramp, 0, MEM_RELEASE);
		g_hookFailReason = "rel32_out_of_range";
		return NULL;
	}
	int newRel = (int)newRel64;
	memcpy(tramp + 4, &newRel, 4);
	tramp[8] = 0xE9;
	DWORD relBack = (DWORD)backDelta;
	memcpy(tramp + 9, &relBack, 4);
	FlushInstructionCache(GetCurrentProcess(), tramp, 32);
	return (void*)tramp;
}

static bool
InstallDetour8(DWORD site, void* hookFn)
{
	// 8-byte detour: E9 rel32 + 3 NOP pad. Instruction-boundary safe at 0x586B00.
	__int64 fwdDelta = (__int64)(uintptr_t)hookFn - ((__int64)site + 5);
	if(!Rel32FitsI32(fwdDelta)){
		g_hookFailReason = "rel32_out_of_range";
		return false;
	}
	BYTE patch[8];
	patch[0] = 0xE9;
	DWORD rel = (DWORD)fwdDelta;
	memcpy(patch + 1, &rel, 4);
	patch[5] = 0x90;
	patch[6] = 0x90;
	patch[7] = 0x90;
	if(!SafeWriteBytesLocal(site, patch, 8)){
		g_hookFailReason = "detour_write_failed";
		return false;
	}
	return true;
}

// Bounded change-only receipt with the key render states (SEH-guarded reads).
// mode: square|vanilla ; src: mask|interior_map
static void
RadarStateReceipt(const char *mode, const char *src)
{
	RwInt32 zw = -1, zt = -1, at = -1, al = -1, cu = -1;
	__try {
		RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, (void*)&zw);
		RwRenderStateGet(rwRENDERSTATEZTESTENABLE, (void*)&zt);
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, (void*)&at);
		RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)&al);
		RwRenderStateGet(rwRENDERSTATECULLMODE, (void*)&cu);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
	void *rt = NULL;
	unsigned vpw = 0, vph = 0, vpx = 0, vpy = 0;
	__try {
		if(d3d9device != NULL){
			IDirect3DSurface9 *rtSurf = NULL;
			if(SUCCEEDED(d3d9device->GetRenderTarget(0, &rtSurf)) && rtSurf != NULL){
				rt = (void*)rtSurf;
				rtSurf->Release();
			}
			D3DVIEWPORT9 vp;
			if(SUCCEEDED(d3d9device->GetViewport(&vp))){
				vpw = vp.Width; vph = vp.Height; vpx = vp.X; vpy = vp.Y;
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
	dbglog("[UISkin] radar draw mode=%s src=%s zw=%d zt=%d atest=%d alpha=%d cull=%d RT=%p VP=%ux%u@%u,%u",
		mode, src, (int)zw, (int)zt, (int)at, (int)al, (int)cu, rt, vpw, vph, vpx, vpy);
}

// --- game function pointers (SA 1.0 US addresses) ---
// Real ABI (disasm-verified): hidden out ptr first, in ptr second, cdecl, ret.
typedef void (__cdecl *TransformRadarPointToScreenSpace_t)(CVector2D* out, const CVector2D* in);
static TransformRadarPointToScreenSpace_t TransformRadarPointToScreenSpaceFn =
	(TransformRadarPointToScreenSpace_t)0x583480;

// CSprite2d::SetMaskVertices(int numVerts, const CVector2D* posn, float depth) @ 0x7279B0
typedef void (__cdecl *SetMaskVertices_t)(int numVerts, const CVector2D* posn, float depth);
static SetMaskVertices_t SetMaskVerticesFn = (SetMaskVertices_t)0x7279B0;

static inline RwIm2DVertex*
RadarMaskVertices(void)
{
	return (RwIm2DVertex*)0xC80468; // CSprite2d::maVertices
}

static inline float
RadarMaskNearScreenZ(void)
{
	// CSprite2d::NearScreenZ (0xC80460). Read defensively.
	__try {
		return *(float*)0xC80460;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return 0.0f;
	}
}

static bool
UiPresetWantsV(void)
{
	if(config == NULL)
		return false;
	if(config->legacyFaithful != 0)
		return false;
	char c = config->uiPreset[0];
	// case-insensitive first char 'V' + NUL (canonical is "V")
	if((c == 'V' || c == 'v') && config->uiPreset[1] == '\0')
		return true;
	return false;
}

// ---- radar accommodation resolution (config-driven) ----------------------
// -1=auto, 0=off, 1=on. Auto: square follows V preset; overlay off when
// square (clear map), on when vanilla; compass follows overlay.
static bool
RadarSquareWanted(void)
{
	if(config == NULL)
		return false;
	if(config->uiRadarSquare == 1)
		return true;
	if(config->uiRadarSquare == 0)
		return false;
	return UiPresetWantsV();
}

static bool
RadarOverlayWanted(bool square)
{
	if(!square)
		return true; // vanilla SA: keep ring/N as-is
	if(config == NULL)
		return false;
	if(config->uiRadarOverlay == 1)
		return true;
	if(config->uiRadarOverlay == 0)
		return false;
	return false; // auto + square => clear map (no oval)
}

static bool
RadarCompassWanted(bool square, bool overlayWanted)
{
	if(!square)
		return true; // vanilla SA: keep N compass as-is
	if(config == NULL)
		return overlayWanted;
	if(config->uiRadarCompass == 1)
		return true;
	if(config->uiRadarCompass == 0)
		return false;
	return overlayWanted; // auto + square => follow overlay
}

static bool
RadarHudContextOk(void)
{
	// Primary HUD-only guard: skip when menu map is being drawn.
	__try {
		unsigned char drawingMap = *(volatile unsigned char*)0xBA67A1; // FrontEndMenuManager.m_bDrawingMap
		if(drawingMap != 0)
			return false;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
	return true;
}

static void
CallOriginalDrawRadarMask(void)
{
	if(g_radarMaskTramp == NULL)
		return;
	((void (__cdecl*)(void))g_radarMaskTramp)();
}

static void
DrawRadarMaskSquare_V(void)
{
	// Replicate original render-state setup (same sequence/values as 0x585700).
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER,     (void*)0);
	RwRenderStateSet(rwRENDERSTATESRCBLEND,          (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND,         (void*)rwBLENDINVSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE,         (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,     (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATESHADEMODE,         (void*)rwSHADEMODEFLAT);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE,       (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,      (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);

	// Square radar: track NO mask at all. The vanilla mask writes near-plane Z
	// over the corners OUTSIDE the disc (alpha 0, ZWRITE on) so the depth-tested
	// radar map sections drawn afterwards are clipped to a circle. Drawing a
	// full-square mask writes that Z over the whole radar and hides ALL map
	// sections (blank minimap, 2026-12-25 21:54 run). Skipping the mask leaves
	// the full square map visible; DrawRadarMap sets its own states next.
	(void)TransformRadarPointToScreenSpaceFn;
	(void)SetMaskVerticesFn;

	// Original restores ALPHATESTFUNCTION to GREATER.
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONGREATER);
}

static void __cdecl
DrawRadarMask_Hook(void)
{
	bool wantSquare = false;
	__try {
		wantSquare = RadarSquareWanted();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		wantSquare = false;
	}

	bool hudOk = false;
	__try {
		hudOk = RadarHudContextOk();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		hudOk = false;
	}

	// Change-only receipt with key states.
	if(!wantSquare || !hudOk){
		if(g_radarSquareModeLast != 0){
			g_radarSquareModeLast = 0;
			RadarStateReceipt("vanilla", "mask");
		}
		CallOriginalDrawRadarMask();
		return;
	}

	if(g_radarSquareModeLast != 1){
		g_radarSquareModeLast = 1;
		{
			bool ov = false, cp = false;
			__try { ov = RadarOverlayWanted(true); cp = RadarCompassWanted(true, ov); } __except(EXCEPTION_EXECUTE_HANDLER) { ov = false; cp = false; }
			RadarStateReceipt("square", "mask");
			dbglog("[UISkin] radar accom overlay=%s compass=%s", ov ? "on" : "off", cp ? "on" : "off");
		}
	}

	__try {
		DrawRadarMaskSquare_V();
		return;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		// Fall through to vanilla if safe. Trampoline is only safe if it was
		// built (it was, or we wouldn't be here) and prologue was verified.
		if(g_radarMaskTramp != NULL){
			__try {
				CallOriginalDrawRadarMask();
				return;
			} __except(EXCEPTION_EXECUTE_HANDLER) {
				// Last resort: restore alpha-test state we know the original ends with.
				__try {
					RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONGREATER);
				} __except(EXCEPTION_EXECUTE_HANDLER) {
				}
				return;
			}
		}
		return;
	}
}

// CRadar::DrawMap (0x586B00) hook: vanilla skips CRadar::DrawRadarMap while
// CGame::currArea != 0 (interior), leaving the HUD radar without map tiles.
// For V mode, draw the map right after the original returns (same order as
// vanilla exterior: mask/map first, blips/ring after).
static void __cdecl
DrawMap_Hook(void)
{
	if(g_drawMapTramp == NULL)
		return;
	__try {
		((void (__cdecl*)(void))g_drawMapTramp)();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return;
	}

	bool wantSquare = false;
	__try {
		wantSquare = RadarSquareWanted();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		wantSquare = false;
	}
	// Fail closed: without the mask hook the exterior radar stays vanilla
	// circular, so do not issue an interior square map either (consistency).
	if(!wantSquare || !g_radarHookInstalled){
		g_radarInteriorModeLast = 0;
		return;
	}

	__try {
		if(*(volatile int*)kRadarModeAddr == 1){ // RADAR_MODE_BLIPS_ONLY
			g_radarInteriorModeLast = 0;
			return;
		}
		if(*(volatile int*)kCurrAreaAddr == 0){ // exterior: vanilla already drew DrawRadarMap
			g_radarInteriorModeLast = 0;
			return;
		}
		if(!RadarHudContextOk())
			return;
		((void (__cdecl*)(void))kDrawRadarMapFn)();
		if(g_radarInteriorModeLast != 1){
			g_radarInteriorModeLast = 1;
			RadarStateReceipt("square", "interior_map");
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// ---- Overlay/compass suppression hooks (V4 accommodations) ----------------
// Addresses/prologues verified against SA 1.0 US gta_sa.exe (14,383,616 B).
// All hooks fail-closed: prologue mismatch => no install => vanilla behavior.

static const DWORD kDrawRadarSpriteSite = 0x585FF0; // CRadar::DrawRadarSprite
static const BYTE  kDrawRadarSpritePrologue[5] = { 0xA0, 0xA1, 0x67, 0xBA, 0x00 }; // mov al,[0xBA67A1]
static const DWORD kDrawRadarSpriteResume = 0x585FF0 + 5;

static const DWORD kDraw4ColorSite = 0x728350; // CSprite2d::Draw(const CRect&, const CRGBA&) — 2-arg thiscall (CRectCRGBA; 4-colour overload is 0x7284B0)
static const BYTE  kDraw4ColorPrologue[5] = { 0x8B, 0x44, 0x24, 0x08, 0x56 }; // mov eax,[esp+8]; push esi
static const DWORD kDraw4ColorResume = 0x728350 + 5;

static const DWORD kHudSpritesBase = 0xBAB1FC; // CHud::Sprites[0], CSprite2d{RwTexture*}=4 bytes
static const DWORD kSpriteRadarDisc = kHudSpritesBase + 3 * 4;      // SPRITE_RADAR_DISC
static const DWORD kSpriteRadarRingPlane = kHudSpritesBase + 4 * 4; // SPRITE_RADAR_RING_PLANE
static const int   kRadarSpriteNorth = 4;

static void* g_drawRadarSpriteTramp = NULL;
static void* g_draw4ColorTramp = NULL;
static bool  g_drawRadarSpriteHookInstalled = false;
static bool  g_draw4ColorHookInstalled = false;
static int   g_radarOverlayLast = -1; // -1 unknown, 0 suppressed, 1 shown
static int   g_radarCompassLast = -1;

static bool
RadarSuppressOverlayNow(void)
{
	// Fail closed: no square pipeline (mask hook not installed) => keep vanilla
	// disc/ring exactly as SA draws them.
	if(!g_radarHookInstalled) return false;
	bool square = false;
	__try { square = RadarSquareWanted(); } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
	if(!square) return false;
	bool overlay = true;
	__try { overlay = RadarOverlayWanted(true); } __except(EXCEPTION_EXECUTE_HANDLER) { overlay = true; }
	if(overlay) return false;
	bool hudOk = false;
	__try { hudOk = RadarHudContextOk(); } __except(EXCEPTION_EXECUTE_HANDLER) { hudOk = false; }
	return hudOk;
}

static bool
RadarSuppressCompassNow(void)
{
	// Fail closed: no square pipeline (mask hook not installed) => keep vanilla N.
	if(!g_radarHookInstalled) return false;
	bool square = false;
	__try { square = RadarSquareWanted(); } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
	if(!square) return false;
	bool overlay = false;
	bool compass = false;
	__try { overlay = RadarOverlayWanted(true); compass = RadarCompassWanted(true, overlay); } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
	if(compass) return false;
	bool hudOk = false;
	__try { hudOk = RadarHudContextOk(); } __except(EXCEPTION_EXECUTE_HANDLER) { hudOk = false; }
	return hudOk;
}

static void
RadarOverlayReceiptMaybe(bool suppressed, const char *src)
{
	int v = suppressed ? 0 : 1;
	if(g_radarOverlayLast == v)
		return;
	g_radarOverlayLast = v;
	dbglog("[UISkin] radar overlay=%s src=%s", suppressed ? "off" : "on", src);
}

static void
RadarCompassReceiptMaybe(bool suppressed)
{
	int v = suppressed ? 0 : 1;
	if(g_radarCompassLast == v)
		return;
	g_radarCompassLast = v;
	dbglog("[UISkin] radar compass=%s src=north", suppressed ? "off" : "on");
}

// CRadar::DrawRadarSprite(spriteId, x, y, alpha) - cdecl, 4 args.
typedef void (__cdecl *DrawRadarSprite_t)(int spriteId, float x, float y, unsigned char alpha);
static void __cdecl
DrawRadarSprite_Hook(int spriteId, float x, float y, unsigned char alpha)
{
	if(spriteId == kRadarSpriteNorth){
		bool suppress = false;
		__try { suppress = RadarSuppressCompassNow(); } __except(EXCEPTION_EXECUTE_HANDLER) { suppress = false; }
		if(suppress){
			RadarCompassReceiptMaybe(true);
			return;
		}
		__try {
			bool square = RadarSquareWanted();
			if(square) RadarCompassReceiptMaybe(false);
		} __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	if(g_drawRadarSpriteTramp != NULL)
		((DrawRadarSprite_t)g_drawRadarSpriteTramp)(spriteId, x, y, alpha);
}

// CSprite2d::Draw(const CRect&, const CRGBA&) - 2-arg thiscall at 0x728350.
// 0x728350 is the 2-stack-arg CRect+CRGBA overload (the 4-colour overload is
// 0x7284B0). MSVC: this in ecx, 2 args on stack, callee pops 8 bytes (ret 8).
// The hook MUST declare exactly those 2 stack args: declaring 5 made the
// wrapper pop 20 bytes per call and drifted the stack on every loading-screen
// sprite, corrupting the boot state machine (launch crash 0x45D436).
typedef void (__fastcall *Draw2Arg_t)(void* self, void* edx, const void* posn, const void* color);
static void __fastcall
Draw2Arg_Hook(void* self, void* edx, const void* posn, const void* color)
{
	DWORD addr = (DWORD)(uintptr_t)self;
	if(addr == kSpriteRadarDisc || addr == kSpriteRadarRingPlane){
		bool suppress = false;
		__try { suppress = RadarSuppressOverlayNow(); } __except(EXCEPTION_EXECUTE_HANDLER) { suppress = false; }
		if(suppress){
			RadarOverlayReceiptMaybe(true, addr == kSpriteRadarDisc ? "radardisc" : "ring_plane");
			return;
		}
		__try {
			bool square = RadarSquareWanted();
			if(square) RadarOverlayReceiptMaybe(false, addr == kSpriteRadarDisc ? "radardisc" : "ring_plane");
		} __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	if(g_draw4ColorTramp != NULL)
		((Draw2Arg_t)g_draw4ColorTramp)(self, edx, posn, color);
}

static bool
InstallDrawRadarSpriteHook(void)
{
	if(g_drawRadarSpriteHookInstalled) return true;
	g_hookFailReason = NULL;
	if(!VerifySiteBytes(kDrawRadarSpriteSite, kDrawRadarSpritePrologue, 5, "DrawRadarSprite")){
		dbglog("[UISkin] radar compass hook skipped reason=prologue_mismatch");
		return false;
	}
	void* tramp = BuildTrampoline5(kDrawRadarSpriteSite, kDrawRadarSpriteResume);
	if(tramp == NULL){
		dbglog("[UISkin] radar compass hook skipped reason=%s",
			g_hookFailReason ? g_hookFailReason : "trampoline_alloc_failed");
		return false;
	}
	if(!InstallDetour5(kDrawRadarSpriteSite, (void*)&DrawRadarSprite_Hook)){
		VirtualFree(tramp, 0, MEM_RELEASE);
		dbglog("[UISkin] radar compass hook skipped reason=%s",
			g_hookFailReason ? g_hookFailReason : "detour_write_failed");
		return false;
	}
	g_drawRadarSpriteTramp = tramp;
	g_drawRadarSpriteHookInstalled = true;
	dbglog("[UISkin] radar compass hook installed addr=0x%X len=5 tramp=0x%p", (unsigned)kDrawRadarSpriteSite, g_drawRadarSpriteTramp);
	return true;
}

static bool
InstallDraw4ColorHook(void)
{
	if(g_draw4ColorHookInstalled) return true;
	g_hookFailReason = NULL;
	if(!VerifySiteBytes(kDraw4ColorSite, kDraw4ColorPrologue, 5, "CSprite2d::Draw4Color")){
		dbglog("[UISkin] radar overlay hook skipped reason=prologue_mismatch");
		return false;
	}
	void* tramp = BuildTrampoline5(kDraw4ColorSite, kDraw4ColorResume);
	if(tramp == NULL){
		dbglog("[UISkin] radar overlay hook skipped reason=%s",
			g_hookFailReason ? g_hookFailReason : "trampoline_alloc_failed");
		return false;
	}
	if(!InstallDetour5(kDraw4ColorSite, (void*)&Draw2Arg_Hook)){
		VirtualFree(tramp, 0, MEM_RELEASE);
		dbglog("[UISkin] radar overlay hook skipped reason=%s",
			g_hookFailReason ? g_hookFailReason : "detour_write_failed");
		return false;
	}
	g_draw4ColorTramp = tramp;
	g_draw4ColorHookInstalled = true;
	dbglog("[UISkin] radar overlay hook installed addr=0x%X len=5 tramp=0x%p", (unsigned)kDraw4ColorSite, g_draw4ColorTramp);
	return true;
}

static bool
InstallDrawRotatingRadarSpriteHook(void)
{
	// DISABLED: 0x581770 is NOT CRadar::DrawRotatingRadarSprite (the real
	// function is 0x584850); 0x581770 falls inside CMenuSystem next to
	// DisplayGridMenu (0x5816E0) and runs during boot/frontend processing.
	// The 8-byte detour + cdecl wrapper there corrupted the frontend state
	// machine (launch crash 0x45D436, ms_pPedPool NULL in MarkEverythingAsNew).
	// Plane ring-plane suppression is dropped; the verified 0x728350 overlay
	// and 0x585FF0 compass hooks remain.
	dbglog("[UISkin] radar ring-plane hook skipped reason=wrong_site_disabled");
	return false;
}

static bool InstallMaskHook(void);
static bool InstallDrawMapHook(void);

void
RadarHooks_Install(void)
{
	static bool s_once = false;
	if(s_once)
		return;
	s_once = true;

	// Square-map hooks (existing). Keep original ordering/guard.
	if(!g_radarHookInstalled){
		if(!InstallMaskHook()){
			// Mask hook is prerequisite for the intended V square-radar flow.
			// Still attempt overlay/compass hooks (independent, fail-closed).
		}else{
			InstallDrawMapHook();
		}
	}else{
		InstallDrawMapHook();
	}

	// Accommodations (overlay/compass). Independent, fail-closed.
	InstallDraw4ColorHook();
	InstallDrawRotatingRadarSpriteHook();
	InstallDrawRadarSpriteHook();
}

static bool
InstallDrawMapHook(void)
{
	if(g_drawMapHookInstalled)
		return true;
	g_hookFailReason = NULL;
	if(!VerifySiteBytes(kDrawMapSite, kDrawMapPrologue, 8, "DrawMap")){
		dbglog("[UISkin] drawmap hook skipped reason=prologue_mismatch");
		return false;
	}
	void* tramp = BuildTrampoline8RelocCall(kDrawMapSite, kDrawMapResume);
	if(tramp == NULL){
		dbglog("[UISkin] drawmap hook skipped reason=%s",
			g_hookFailReason ? g_hookFailReason : "trampoline_alloc_failed");
		return false;
	}
	if(!InstallDetour8(kDrawMapSite, (void*)&DrawMap_Hook)){
		dbglog("[UISkin] drawmap hook skipped reason=%s",
			g_hookFailReason ? g_hookFailReason : "detour_write_failed");
		VirtualFree(tramp, 0, MEM_RELEASE);
		return false;
	}
	g_drawMapTramp = tramp;
	g_drawMapHookInstalled = true;
	dbglog("[UISkin] drawmap hook installed addr=0x%X len=8 tramp=0x%p", (unsigned)kDrawMapSite, g_drawMapTramp);
	return true;
}

static bool
InstallMaskHook(void)
{
	if(g_radarHookInstalled)
		return true;
	g_hookFailReason = NULL;

	if(!RadarHooks_VerifyPrologue()){
		// VerifySiteBytes already logged drift/unreadable; emit required receipt.
		dbglog("[UISkin] radar hook skipped reason=prologue_mismatch");
		return false;
	}

	void* tramp = BuildTrampoline6(kDrawRadarMaskSite, kDrawRadarMaskResume);
	if(tramp == NULL){
		dbglog("[UISkin] radar hook skipped reason=%s",
			g_hookFailReason ? g_hookFailReason : "trampoline_alloc_failed");
		return false;
	}
	g_radarMaskTramp = tramp;
	g_radarMaskTrampAddr = (DWORD)(uintptr_t)tramp;

	if(!InstallDetour6(kDrawRadarMaskSite, (void*)&DrawRadarMask_Hook)){
		// Fault cleanup: free the already-built trampoline (was leaked before).
		dbglog("[UISkin] radar hook skipped reason=%s",
			g_hookFailReason ? g_hookFailReason : "detour_write_failed");
		VirtualFree(tramp, 0, MEM_RELEASE);
		g_radarMaskTramp = NULL;
		g_radarMaskTrampAddr = 0;
		return false;
	}

	g_radarHookInstalled = true;
	dbglog("[UISkin] radar hook installed addr=0x%X len=6 tramp=0x%p", (unsigned)kDrawRadarMaskSite, g_radarMaskTramp);
	return true;
}
