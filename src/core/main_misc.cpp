// main_misc.cpp - role "misc", split out of main.cpp.
// Function bodies unchanged; only file placement and, where a symbol
// crosses a TU, its linkage changed. Shared declarations:
// main_internal.h.
#include "main_internal.h"


void (*CTagManager__RenderTagForPC)(RpAtomic *atomic);
void (*CTagManager__SetupAtomic_orig)(RpAtomic *atomic);
void
CTagManager__SetupAtomic(RpAtomic *atomic)
{
	if(!atomic){
		if(dbglog_first("tag_setup_null_atomic"))
			dbglog("[Tag] SetupAtomic skipped: null atomic");
		return;
	}
	if(CTagManager__SetupAtomic_orig)
		CTagManager__SetupAtomic_orig(atomic);
	else if(dbglog_first("tag_setup_null_orig"))
		dbglog("[Tag] SetupAtomic: original callback is NULL - skipping original");
	/* Set the building pipeline so we have control over drawing.
	 * Note that we need the non-DN version. This works because this function
	 * is called after the building pipeline has already been set up. */
	if(CCustomBuildingPipeline__ObjPipeline){
		SetPipelineID(atomic, RSPIPE_PC_CustomBuilding_PipeID);
		RpAtomicSetPipeline(atomic, CCustomBuildingPipeline__ObjPipeline);
		atomic->pipeline = CCustomBuildingPipeline__ObjPipeline;
	}else if(dbglog_first("tag_setup_null_pipeline")){
		dbglog("[Tag] SetupAtomic: CCustomBuildingPipeline__ObjPipeline is NULL - leaving atomic pipeline untouched");
	}
}
void
CTagManager__RenderTag(RpAtomic *atomic)
{
	if(!atomic){
		if(dbglog_first("tag_render_null_atomic"))
			dbglog("[Tag] RenderTag skipped: null atomic");
		return;
	}
	if(iCanHasbuildingPipe){
		/* building pipe can handle accurate PS2 behaviour */
		assert(atomic->pipeline == CCustomBuildingPipeline__ObjPipeline);
		if(atomic->renderCallBack)
			atomic->renderCallBack(atomic);
		else if(dbglog_first("tag_render_null_cb"))
			dbglog("[Tag] RenderTag: atomic renderCallBack is NULL on building-pipe path - draw skipped");
	}else{
		/* Otherwise fall back */
		// Pre-seeded + clamped: a failed RwRenderStateGet leaves the out-param
		// untouched, and the restore below pushes it straight back into the rw
		// cache — an uninitialized/out-of-range ref must never reach the device.
		// Same convention as setMoonAlphaBlendStates / grassRenderCallback.
		int alpharef = 64;
		RwBool got = RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)&alpharef);
		if(!got && dbglog_first("tag_alpharef_get_fail"))
			dbglog("[Tag] RenderTag: ALPHATESTFUNCTIONREF get failed - restoring forced ref 64");
		if(alpharef < 0) alpharef = 0;
		if(alpharef > 255) alpharef = 255;
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)64);
		if(CTagManager__RenderTagForPC){
			// SEH fence: if the original faults, the forced ALPHATESTREF=64
			// must still be restored (same pattern as CClouds__Render_hygiene).
			static DWORD s_tagFaultCode;
			__try {
				CTagManager__RenderTagForPC(atomic);
			} __except((s_tagFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)) {
				if(dbglog_throttle("tag_render_fault"))
					dbglog("[Tag] RenderTag: original faulted code=0x%08X - alpharef restored", s_tagFaultCode);
			}
		}else if(dbglog_first("tag_render_null_orig"))
			dbglog("[Tag] RenderTag: RenderTagForPC original is NULL on fallback path - draw skipped");
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)alpharef);
	}
}

void CMessages__AddMessageJumpQWithNumber(char* text, unsigned int time, unsigned short flag, int n1, int n2, int n3, int n4, int n5, int n6, bool bPreviousBrief)
{
	((void(__cdecl*)(char*, unsigned int, unsigned short, int, int, int, int, int, int, bool))0x69E4E0)(text, time, flag, n1, n2, n3, n4, n5, n6, bPreviousBrief);
}

int
FX::GetFxQuality_ped(void)
{
	if(config && config->pedShadows >= 0)
		return config->pedShadows ? 3 : 0;
	return this ? this->fxQuality : 0;
}

int
FX::GetFxQuality_stencil(void)
{
	// Read `this` FIRST: the probe below is a cdecl call and ECX (this) is
	// caller-saved, so it must not be dereferenced afterwards.
	int quality = this ? this->fxQuality : 0;
	// Shadow-pass state probe (throttled, read-only): this function is called
	// from INSIDE the game's stencil-shadow code (call sites 0x7113B8,
	// 0x711D95, 0x70F9B8 - the prologues that then check `quality >= 1`), so
	// the stencil/depth block logged here is exactly what the shadow pass
	// INHERITS from the previous frame's writers. Nothing in this codebase
	// writes D3DRS_STENCIL* or D3DRS_ZFUNC; the probe shows the inherited
	// func/ref/ops and whether the depth state the stencil test depends on
	// has drifted between the RW driver cache and the device (see
	// pipeProbeShadowState, pipelinecommon.cpp).
	extern void pipeProbeShadowState(const char *tag);
	pipeProbeShadowState("shadow_state");
	if(config && config->stencilShadows >= 0)
		return config->stencilShadows ? 3 : 0;
	return quality;
}

unsigned __int64 rand_seed = 1;

int ps2rand()
{
	rand_seed = 0x5851F42D4C957F2D * rand_seed + 1;
	return ((rand_seed >> 32) & 0x7FFFFFFF);
}

void ps2srand(unsigned int seed)
{
	rand_seed = seed;
}

void __declspec(naked) floatbitpattern(void)
{
	_asm {
		fstp [esp-4]
		mov eax, [esp-4]
		sar eax,1
		ret
	}
}

WRAPPER void gtasrand(unsigned int seed) { EAXJMP(0x821B11); }

void
mysrand(unsigned int seed)
{
	gtasrand(ps2rand());
//	gtasrand(seed);
}

WRAPPER void
CreateRoadsignTexture_RwTextureSetName_orig(RwTexture* texture, char* name) { EAXJMP(0x7F38A0); }

// texdb owner (extras/texdb.cpp); declared locally like the other cross-lane
// symbols in this split TU.
extern bool texdbAlive;

void CreateRoadsignTexture_RwTextureSetName(RwTexture* texture, char* name)
{
	if(!texture){
		if(dbglog_first("roadsign_tex_null"))
			dbglog("[Roadsign] RwTextureSetName skipped: null texture");
		return;
	}
	strcpy_s(texture->name, 32, "roadsign");
	// Plugin-slot write has the same preconditions as texdb_lookup.cpp:
	// texdbOffset must be a registered positive offset (0 lands on the
	// RwTexture header, -1 before the allocation) and the db must still be
	// alive; the slot is never handed a NULL TexInfo.
	if(texdbOffset > 0 && texdbAlive){
		TexInfo *info = FindTexInfo("roadsign");
		if(info)
			*RWPLUGINOFFSET(TexInfo*, texture, texdbOffset) = info;
		else if(dbglog_first("roadsign_tex_no_info"))
			dbglog("[Roadsign] FindTexInfo(\"roadsign\") returned NULL - texture plugin slot left untouched");
	}else if(dbglog_first("roadsign_texdb_unavailable")){
		dbglog("[Roadsign] texdb unavailable (offset=%d alive=%d) - texture plugin slot left untouched",
		       (int)texdbOffset, (int)texdbAlive);
	}
	CreateRoadsignTexture_RwTextureSetName_orig(texture, name);
}

WRAPPER RpAtomic*
CreateRoadsignAtomicA_RpAtomicSetGeometry_orig(RpAtomic* atomic, RpGeometry* geometry, int sameBoundingSphere) { EAXJMP(0x749D40); }

void
CreateRoadsignAtomicA_RpAtomicSetGeometry(RpAtomic* atomic, RpGeometry* geometry, int sameBoundingSphere)
{
	// still not good, maybe create a new one for specially for roadsign
	// try looking at roadsign text without roadsign plate, the text should be smooth like that
	if(!atomic){
		if(dbglog_first("roadsign_atomic_null"))
			dbglog("[Roadsign] RpAtomicSetGeometry skipped: null atomic");
		return;
	}
	if(CCustomBuildingPipeline__ObjPipeline){
		SetPipelineID(atomic, RSPIPE_PC_CustomBuilding_PipeID);
		RpAtomicSetPipeline(atomic, CCustomBuildingPipeline__ObjPipeline);
		atomic->pipeline = CCustomBuildingPipeline__ObjPipeline;
	}else if(dbglog_first("roadsign_atomic_null_pipeline")){
		dbglog("[Roadsign] RpAtomicSetGeometry: CCustomBuildingPipeline__ObjPipeline is NULL - atomic pipeline left untouched");
	}

	CreateRoadsignAtomicA_RpAtomicSetGeometry_orig(atomic, geometry, sameBoundingSphere);
}


/*
struct CVector { float x, y, z; };
WRAPPER void CWaterLevel__CalculateWavesForCoordinate(int x, int y, float a3, float a4, float *z, float *colorMult, float *a7, CVector *vecnormal){ EAXJMP(0x6E6EF0); }
void
CWaterLevel__CalculateWavesForCoordinate_hook(int x, int y, float a3, float a4, float *z, float *colorMult, float *a7, CVector *vecnormal)
{
	CWaterLevel__CalculateWavesForCoordinate(x, y, a3, a4, z, colorMult, a7, vecnormal);
	*colorMult = 0.577f;
}
*/

// Pre-seeded + sanitized (never bare rw-NA): a failed RwRenderStateGet
// leaves the out-param untouched, and restoreMoonAlphaBlendStates pushes
// this straight back into the rw cache — a stale NA(0)/garbage func must
// never reach the device. Same convention as D3D9RenderDual /
// CSkidmarks__Render.
static int alphafunc = rwALPHATESTFUNCTIONGREATEREQUAL;
static void setMoonAlphaBlendStates(void){
	RwBool got = RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphafunc);
	if(!got || alphafunc < rwALPHATESTFUNCTIONNEVER || alphafunc > rwALPHATESTFUNCTIONALWAYS){
		if(dbglog_first("moonmask_alphafunc_fallback"))
			dbglog("[MoonMask] ALPHATESTFUNCTION get %s (raw=%d) - using fallback %d",
			       got ? "out of range" : "failed", (int)alphafunc,
			       (int)rwALPHATESTFUNCTIONGREATEREQUAL);
		alphafunc = rwALPHATESTFUNCTIONGREATEREQUAL;
	}
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
	RwD3D9SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, 1);
	RwD3D9SetRenderState(D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
	RwD3D9SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_SRCALPHA);
	RwD3D9SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_ZERO);
}
static void restoreMoonAlphaBlendStates(void){
	RwD3D9SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, 0);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)alphafunc);
}
// SEH-fenced moon-mask bracket (fault-in-0x70D000 restore fix).
// 0x70D000 (moon-mask quad draw) is cdecl with its arguments ALREADY laid
// out on the stack by the vanilla caller (0x713C20-0x713C49 float stores
// into the pre-reserved arg block; the 0x713C4C site was a direct
// `call 0x70D000`) — a plain C wrapper would shift every argument by one
// slot. The asm below therefore re-bases esp onto the arg block ([ebp+8] in
// this frame == the vanilla pre-call esp) before the call, so 0x70D000 sees
// exactly the vanilla stack shape: [its ret][arg0][arg1]... The call's
// return slot is FORCED to overlap this frame's saved return address
// ([ebp+4]) — it is parked in POD statics and restored after the fence on
// BOTH the normal and the faulted (SEH) path. ebp stays valid throughout
// (the asm never touches it and 0x70D000 is ABI-bound to preserve it), the
// fence blocks hold POD only (C2712-safe), and the restore runs
// unconditionally after the fence — a fault in 0x70D000 can no longer skip
// the SEPARATEALPHABLENDENABLE=0 restore (the old naked
// call/call/sequence jumped straight to the game's SEH on a fault).
static DWORD moonMaskSavedRet;
static DWORD moonMaskSavedEsp;
static DWORD moonMaskFaultCode;

static void __declspec(noinline) renderMoonMaskBody(void)
{
	// INI moonMaskAlpha (default 1 = ON): 0 = the moon-mask draw runs with
	// the game's untouched alpha states (no SEPARATEALPHA/ALPHAFUNC bracket)
	// — bisect lever for this repair. The set and the restore are gated by
	// the SAME expression so they can never get out of pair. Evaluated with
	// `config` directly (no local object inside a function that uses __try:
	// C2712).
	__try{
		if(!config || config->moonMaskAlpha)
			setMoonAlphaBlendStates();
	}__except((moonMaskFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)){
		if(dbglog_first("moonmask_set_fault"))
			dbglog("[MoonMask] setMoonAlphaBlendStates faulted code=0x%08X - continuing",
			       moonMaskFaultCode);
	}
	__try{
		_asm {
			mov  eax, [ebp+4]
			mov  dword ptr [moonMaskSavedRet], eax
			mov  dword ptr [moonMaskSavedEsp], esp
			lea  esp, [ebp+8]
			mov  eax, 0x70D000
			call eax
		}
	}__except((moonMaskFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)){
		// 0x70D000 faulted — swallowed here so the frame recovery +
		// restore below still run.
		if(dbglog_first("moonmask_draw_fault"))
			dbglog("[MoonMask] 0x70D000 faulted code=0x%08X - frame recovered, alpha states restored",
			       moonMaskFaultCode);
	}
	// Unconditional frame recovery (normal AND SEH paths): put the parked
	// return address back and re-base esp onto the compiler frame.
	_asm {
		mov  eax, dword ptr [moonMaskSavedRet]
		mov  [ebp+4], eax
		mov  esp, dword ptr [moonMaskSavedEsp]
	}
	__try{
		if(!config || config->moonMaskAlpha)
			restoreMoonAlphaBlendStates();
	}__except((moonMaskFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)){
		if(dbglog_first("moonmask_restore_fault"))
			dbglog("[MoonMask] restoreMoonAlphaBlendStates faulted code=0x%08X",
			       moonMaskFaultCode);
	}
}
void __declspec(naked) renderMoonMask(void)
{
	_asm {
		call renderMoonMaskBody
		push 0x713C51
		retn
	}
}
