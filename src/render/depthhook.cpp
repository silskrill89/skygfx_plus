// depthhook.cpp - DEPTH HOOK REMOVED - deferred indefinitely (2026-12-20).
//
// The INTZ direct-binding depth hook is gone by user decision: it only caused
// bugs. This TU is now a FORWARDING LAYER only (2026-12-26 depth dedupe): the
// depth source state itself is owned by postfx_depth.cpp (postfx_internal.h
// seam). Every accessor below answers from that one owner's state and does NO
// device work - no vtable hooks, no INTZ resources, no device interception.
//
// Why forward instead of hard-return constants: the owner is the single
// source of truth for "is an INTZ pair live" (PostFX_DepthSource). While the
// hook is removed the INTZ arm can never be selected, so the observable
// results below are IDENTICAL to the old constant stubs (generation 0,
// texture/surface NULL, depth unavailable) - but a future INTZ source only
// has to land in the owner, not here.
//
// LANDMINE (do not "improve"): DepthHook_IsDepthUnavailable() answers about
// INTZ ONLY and must keep returning true whenever no INTZ pair exists - even
// while the prepass alias is live. postfx_ssao.cpp:131 gates its legacy
// standalone-INTZ creation path on this answer; making it prepass-aware would
// resurrect that dead path, which then overwrites the prepass alias
// (g_ssaoDepthTex) without releasing it.

#include "depthhook.h"

// Declared in skygfx.h; declared locally like pipeline_shaders.cpp does to keep
// this TU free of the full skygfx.h include graph.
extern void dbglog(const char *fmt, ...);

// postfx_depth.cpp - the single owner of depth-source state (see
// postfx_internal.h seam). Forwarded to by the accessors below.
#define POSTFX_DEPTH_SRC_NONE    0
#define POSTFX_DEPTH_SRC_INTZ    1
#define POSTFX_DEPTH_SRC_PREPASS 2
extern int PostFX_SelectDepthSource(IDirect3DTexture9 **outTex, IDirect3DSurface9 **outSurf);
extern int PostFX_DepthSource(void);
extern unsigned PostFX_DepthAliasGeneration(void);

// Consumers (menu_sections.cpp, waterPipe.cpp and friends) still read these
// globals directly. They are never assigned: no INTZ texture or surface
// exists without the removed hook. Kept as the raw "is INTZ present" view;
// everything else goes through the owner above.
IDirect3DTexture9 *g_intzTex = NULL;
IDirect3DSurface9 *g_intzSurf = NULL;

// Bounded availability receipt: emitted at most once per session, from the
// first DepthHook_* accessor actually used (postfx init, or the alias refresh
// when the prepass is disabled), so the log always names why depth is
// unavailable regardless of which consumer asks first.
static void DepthHook_ReceiptOnce(const char *accessor)
{
	static bool s_receiptLogged = false;
	if(s_receiptLogged)
		return;
	s_receiptLogged = true;
	dbglog("[DepthHook] inert: no hook armed, no device reset handling, depth reported unavailable (accessor=%s) - non-hooking source is depthPrepass when depthPrepassEnable=1",
	       accessor ? accessor : "?");
}

void DepthHook_Install(IDirect3DDevice9 *) {}

void DepthHook_Suspend(void) {}

void DepthHook_Restore(void) {}

void DepthHook_ReleaseResources(void) {}

unsigned DepthHook_IntzGeneration(void)
{
	// Generation of the owner's borrowed alias (0 unless an INTZ pair is
	// aliased). envmap.cpp:133 / main_scene.cpp:610 use this as a device-
	// generation counter for their raster caches; it stays 0 while the hook
	// is removed (see docs/reports/dedupe-depth-owner.md for the follow-up).
	return PostFX_DepthAliasGeneration();
}

bool DepthHook_IsDepthUnavailable(void)
{
	DepthHook_ReceiptOnce("IsDepthUnavailable");
	// INTZ-only answer (see LANDMINE above): true unless a complete INTZ
	// pair is the live source. The prepass alias does NOT count here.
	return PostFX_DepthSource() != POSTFX_DEPTH_SRC_INTZ;
}

IDirect3DTexture9 *DepthHook_GetDepthTexture(unsigned *generation)
{
	DepthHook_ReceiptOnce("GetDepthTexture");
	if(generation)
		*generation = PostFX_DepthAliasGeneration();
	// Forwarded: the INTZ source of record, never the prepass alias -
	// consumers treat this API as "the INTZ pair" (postfx_ssao.cpp:114).
	IDirect3DTexture9 *tex = NULL;
	if(PostFX_SelectDepthSource(&tex, NULL) == POSTFX_DEPTH_SRC_INTZ)
		return tex;
	return NULL;
}

IDirect3DSurface9 *DepthHook_GetDepthSurface(unsigned *generation)
{
	DepthHook_ReceiptOnce("GetDepthSurface");
	if(generation)
		*generation = PostFX_DepthAliasGeneration();
	IDirect3DSurface9 *surf = NULL;
	if(PostFX_SelectDepthSource(NULL, &surf) == POSTFX_DEPTH_SRC_INTZ)
		return surf;
	return NULL;
}

void DepthHook_RegisterIntzRecreateCallback(DepthHookIntzRecreateFn) {}
