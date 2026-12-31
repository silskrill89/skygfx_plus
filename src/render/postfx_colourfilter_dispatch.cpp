// =============================================================================
// postfx_colourfilter_dispatch.cpp - colour-filter dispatch table split out
// of postfx.cpp: ColourFilterCtx/ColourFilterDesc (types moved verbatim to
// postfx_internal.h), cfPassVanillaPC/PS2/Mobile/III/VC/Modern/GTAIV,
// s_colourFilterDescs[] + s_colourFilterDescCount + static_assert,
// FindColourFilterDesc and ColourFilterDescTableOK.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original (plus this header). Linkage edits in this
// step: cfPassVanillaPC, s_colourFilterDescCount, FindColourFilterDesc and
// ColourFilterDescTableOK lose `static` (s_colourFilterDescCount gains `extern`
// for external linkage on a namespace-scope const) so ColourFilter_switch in
// postfx.cpp can reach them; all are declared in postfx_internal.h under the
// postfx_colourfilter_dispatch.cpp seam. s_colourFilterDescs[] and the other
// cfPass* helpers stay TU-private (static).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"


// ---------------------------------------------------------------------------
// Colour-filter dispatch table
// ---------------------------------------------------------------------------
// One descriptor per COLORFILTER_* id drives the dispatch in
// ColourFilter_switch. Each variant body below is the former switch case moved
// verbatim into a pass function, so the table owns the selection without
// touching any variant's behaviour. `psName` names the pixel shader the
// variant dispatches (diagnostic only - never read by the passes).


// COLORFILTER_NONE / PC / unknown-id fallback: the game's own SA filter.
void cfPassVanillaPC(const ColourFilterCtx &ctx)
{
	CPostEffects::ColourFilter(ctx.rgb1pc, ctx.rgb2pc);
}

static void cfPassPS2(const ColourFilterCtx &ctx)
{
	if(postfx_lf()){ cfPassVanillaPC(ctx); return; }
	CPostEffects::ColourFilter_PS2(ctx.rgb1, ctx.rgb2);
}

static void cfPassMobile(const ColourFilterCtx &ctx)
{
	if(postfx_lf()){ cfPassVanillaPC(ctx); return; }
	if(!UG_mod)
		CPostEffects::ColourFilter_Mobile(ctx.rgb1, ctx.rgb2);
}

static void cfPassIII(const ColourFilterCtx &ctx)
{
	if(postfx_lf()){ cfPassVanillaPC(ctx); return; }
	CPostEffects::ColourFilter_Generic(ctx.rgb1pc, ctx.rgb2pc, iiiTrailsPS);
}

static void cfPassVC(const ColourFilterCtx &ctx)
{
	if(postfx_lf()){ cfPassVanillaPC(ctx); return; }
	CPostEffects::ColourFilter_Generic(ctx.rgb1, ctx.rgb2, vcTrailsPS);
}

static void cfPassModern(const ColourFilterCtx &ctx)
{
	if(postfx_lf()){ cfPassVanillaPC(ctx); return; }
	// CRITICAL: Copy camera raster to pRasterFrontBuffer BEFORE grading.
	CPostEffects::UpdateFrontBuffer();

	CPostEffects::ColourFilter_Modern(ctx.rgb1, ctx.rgb2);
}

static void cfPassGTAIV(const ColourFilterCtx &ctx)
{
	if(postfx_lf()){ cfPassVanillaPC(ctx); return; }
	// Bypass mode - no color filter applied.
	// GTAIV filter removed - we rely on SA's own timecycle/carcols values.
	// The dispatch table selects this pass only for colorFilter ==
	// COLORFILTER_GTAIV, so the bypass runs unconditionally.
	// CRITICAL: unbind shaders to prevent UI corruption.
	RwD3D9SetPixelShader(NULL);
	RwD3D9SetVertexShader(NULL);
	// Stage-0 cache sync: clear the rw texture-raster slot and commit it through
	// the driver cache BEFORE the raw unbind, so applied[] cannot keep a stale
	// raster while the device stage 0 is NULL (the next rw-cache consumer would
	// otherwise see a value no-op and sample an unbound stage 0).
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	_rwD3D9RenderStateFlushCache();
	RwD3D9SetTexture(NULL, 0);
	RwD3D9SetTexture(NULL, 1);
}

static const ColourFilterDesc s_colourFilterDescs[] = {
	{ COLORFILTER_NONE,   "NONE",   "vanilla",                cfPassVanillaPC },
	{ COLORFILTER_PS2,    "PS2",    "ColourFilter_PS2",       cfPassPS2 },
	{ COLORFILTER_PC,     "PC",     "vanilla",                cfPassVanillaPC },
	{ COLORFILTER_MOBILE, "MOBILE", "ColourFilter_Mobile",    cfPassMobile },
	{ COLORFILTER_III,    "III",    "iiiTrailsPS",            cfPassIII },
	{ COLORFILTER_VC,     "VC",     "vcTrailsPS",             cfPassVC },
	{ COLORFILTER_VCS,    "VCS",    "vcTrailsPS",             cfPassVC },
	{ COLORFILTER_GTAIV,  "GTAIV",  "none (IV bypass)",       cfPassGTAIV },
	{ COLORFILTER_MODERN, "MODERN", "gradingPS+tonemapPassPS", cfPassModern },
};

extern const size_t s_colourFilterDescCount =
	sizeof(s_colourFilterDescs) / sizeof(s_colourFilterDescs[0]);

// Compile-time coverage: the table has exactly one slot per enum value.
static_assert(sizeof(s_colourFilterDescs) / sizeof(s_colourFilterDescs[0]) ==
	(size_t)(COLORFILTER_MODERN + 1),
	"colour-filter descriptor table must cover every COLORFILTER_* id");

const ColourFilterDesc *FindColourFilterDesc(int id)
{
	for(size_t i = 0; i < s_colourFilterDescCount; i++){
		if(s_colourFilterDescs[i].id == id)
			return &s_colourFilterDescs[i];
	}
	return NULL;
}

// Table-driven self-check (runs once): every descriptor's id must equal its
// slot and every field must be set, so the linear lookup and the enum stay in
// lockstep. Logged from the [FilterDispatch] receipt under postfxDumpDebug.
bool ColourFilterDescTableOK(void)
{
	for(size_t i = 0; i < s_colourFilterDescCount; i++){
		if(s_colourFilterDescs[i].id != (int)i ||
		   !s_colourFilterDescs[i].name ||
		   !s_colourFilterDescs[i].psName ||
		   !s_colourFilterDescs[i].pass)
			return false;
	}
	return true;
}

