// ---------------------------------------------------------------------------
// shadow_system.cpp - ONE shadow resolver (mirror of vehicle_system.cpp).
//
// Pure read of Config -> ShadowStack; no D3D, no device, no hidden state.
// The only side effect in this TU is the change-gated [ShadowSys] receipt
// (funnelled through Shadows_Receiptf - the shadow lane's single writer).
//
// Application lives in Shadows_ConfigureFromIni (shadows.cpp): the umbrella
// fold composes an explicit modern-class style into the EXISTING levers
// (shadowMode / sunShadowEnable) before the normal mapping, so every existing
// consumer (facade mapping, refreshIni's SunShadow wiring, the menu display,
// the INI save) sees one consistent value.
//
// Design + preset table: docs/reports/shadow-system-mcla-rage.md section 3.
// ---------------------------------------------------------------------------

#include "../skygfx.h"
#include "shadow_system.h"
#include "shadows.h"

#include <string.h>

// Direct-light pin mode (main_lights.cpp; same declaration weather_dir.cpp
// and pipeline_lights.cpp use) - reported by [ShadowParity] only.
extern int Lights_DirPinMode(void);

// ---------------------------------------------------------------------------
// Names
// ---------------------------------------------------------------------------

const char *
ShadowSys_StyleName(int style)
{
	switch(style){
	case SHADOW_STYLE_AUTO:   return "auto";
	case SHADOW_STYLE_LEGACY: return "legacy";
	case SHADOW_STYLE_MODERN: return "modern";
	case SHADOW_STYLE_MCLA:   return "mcla";
	case SHADOW_STYLE_GTAIV:  return "gtaiv";
	case SHADOW_STYLE_GTAV:   return "gtav";
	default:                  return "?";
	}
}

const char *
ShadowSys_TierName(int tier)
{
	switch(tier){
	case SHADOW_TIER_LEGACY:   return "legacy";
	case SHADOW_TIER_CONTRACT: return "contract";
	case SHADOW_TIER_MAP:      return "map";
	case SHADOW_TIER_CSM:      return "csm";
	default:                   return "?";
	}
}

// ---------------------------------------------------------------------------
// Resolver
// ---------------------------------------------------------------------------

static int
ssClamp(int v, int lo, int hi)
{
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

void
ShadowSys_Resolve(ShadowStack *out, const Config *c)
{
	ShadowStack s;
	int style;
	int explicitStyle;
	int mode;
	int contractKey;
	int mapKey;

	if(!out)
		return;
	memset(&s, 0, sizeof(s));

	if(!c)
		c = config;
	if(!c){
		// No Config yet: report-only legacy mirror, nothing to apply.
		s.style = SHADOW_STYLE_LEGACY;
		s.styleName = ShadowSys_StyleName(s.style);
		s.explicitStyle = 0;
		s.legacy = 1;
		s.costTier = SHADOW_TIER_LEGACY;
		s.useStencilVolume = 1;
		s.alphaScale = 1.0f;	// vanilla darkness, no row may move it
		*out = s;
		return;
	}

	style = ssClamp(c->shadowStyle, 0, 5);
	explicitStyle = (style >= 1) ? 1 : 0;

	// Existing levers (today's behavior, mirrored - never changed here).
	mode = ssClamp(c->shadowMode, 0, 3);
	contractKey = c->shadowContractEnable ? 1 : 0;
	mapKey = c->sunShadowEnable ? 1 : 0;

	// legacyFaithful floor: byte-identical legacy path; no new technique may
	// activate through this resolver (the fold in shadows.cpp is gated on
	// !s.legacy too).
	if(c->legacyFaithful)
		style = SHADOW_STYLE_LEGACY;

	if(style == SHADOW_STYLE_AUTO){
		// AUTO = report-only: mirror exactly what the existing keys already
		// ask for. The resolver turns NOTHING on in this branch.
		s.useContract = (mode >= 2 || contractKey) ? 1 : 0;
		s.useSunMap   = mapKey;			// sunShadowEnable is today's master switch
		s.useBiasModel = c->shadowBiasModel ? 1 : 0;
		s.style = s.useSunMap ? SHADOW_STYLE_MODERN :
		          (s.useContract ? SHADOW_STYLE_MODERN : SHADOW_STYLE_LEGACY);
		// AUTO never claims an explicit preset: keep the reported style as the
		// technique mirror, but explicitStyle stays 0 so the fold never fires.
	}else{
		s.style = style;
		// Past-title rows are the modern best-of stack plus a technique intent:
		s.useContract   = (style >= SHADOW_STYLE_MODERN) ? 1 : 0;
		s.useSunMap     = (style >= SHADOW_STYLE_MODERN) ? 1 : 0;
		s.useBiasModel  = (style >= SHADOW_STYLE_MODERN) ? 1 : 0;
		if(style == SHADOW_STYLE_LEGACY){
			s.useContract = 0;
			s.useSunMap = 0;
			s.useBiasModel = 0;
		}
	}

	s.explicitStyle = explicitStyle;
	// Base the floor flag on the RESOLVED style: in the AUTO branch s.style is
	// the technique mirror (legacy row when no new technique is on), and the
	// legacyFaithful floor already forced `style` to LEGACY above.
	s.legacy = (s.style == SHADOW_STYLE_LEGACY) ? 1 : 0;
	s.styleName = ShadowSys_StyleName(s.style);

	// Cascades: the shipped scaffold is a single cascade (sunShadow.cpp).
	// 2+ = the RAGE/IV 4-cascade atlas - NOT shipped, see report section 2
	// (kept as an explicit field so the intent is visible in the receipt).
	s.sunCascades = s.useSunMap ? 1 : 0;

	// PCF quality: shipped 4-tap hash-rotated Poisson; gtav widens it (the
	// 8-tap Vogel/PCSS upgrade is a documented TODO in the report section 2).
	s.pcfQuality = !s.useSunMap ? 0 : (s.style == SHADOW_STYLE_GTAV ? 2 : 1);

	// V-model decal distance/edge fade rides the contract composite
	// (Shadows_DecalOpacity -> ShadowContract_CompositeDecalColor).
	s.decalFade = s.useContract;

	// The engine's stencil volumes (peds/vehicles/blobs, CShadows) are kept
	// in EVERY style - they are the only per-object shadow the game has and
	// the modern stack adds on top of them, never removes them.
	s.useStencilVolume = 1;

	// Cluster/forward-plus tier: the INI key verbatim (default 0 = off; the
	// per-light shadow consumer is a documented stub, report section 4).
	s.clusterShadowTier = ssClamp(c->clusterShadowTier, 0, 2);

	// Shadow darkness PIN (shadow-shading-parity.md S5): every style row -
	// legacy, modern, mcla, gtaiv, gtav - resolves alphaScale = 1.000, i.e.
	// the vanilla cast-shadow law (exe 0x711642, timecycle m_nShadowStrength).
	// Softness (pcfQuality) is the only thing a row may change; darkness is
	// never a preset axis. Explicitly assigned on every path so a future row
	// cannot inherit a zero from the memset.
	s.alphaScale = 1.0f;

	// Cost tier: highest technique that is actually on.
	s.costTier = s.useSunMap ? SHADOW_TIER_MAP :
	             (s.useContract ? SHADOW_TIER_CONTRACT : SHADOW_TIER_LEGACY);

	*out = s;
}

// ---------------------------------------------------------------------------
// ONE receipt: change-gated on the composed values + 2 s throttle, hard cap
// 8 lines/session (same shape as the [Veh] receipt gate).
// ---------------------------------------------------------------------------

void
ShadowSys_Receipt(const ShadowStack *s, const char *route)
{
	static unsigned int s_last = 0xFFFFFFFFu;
	static int s_logged = 0;
	unsigned int sig;

	if(!s)
		return;
	sig = (unsigned int)s->style
	    | ((unsigned int)s->costTier << 4)
	    | ((unsigned int)s->useContract << 8)
	    | ((unsigned int)s->useSunMap << 9)
	    | ((unsigned int)s->sunCascades << 10)
	    | ((unsigned int)s->pcfQuality << 12)
	    | ((unsigned int)s->useBiasModel << 14)
	    | ((unsigned int)s->decalFade << 15)
	    | ((unsigned int)s->clusterShadowTier << 16)
	    | ((unsigned int)s->legacy << 18);
	if(sig == s_last && s_logged > 0)
		return;
	if(!dbglog_throttle("ShadowSys") && s_logged > 0)
		return;
	if(s_logged >= 8)
		return;
	s_last = sig;
	s_logged++;
	Shadows_Receiptf(NULL,
		"[ShadowSys] style=%s(%d)%s tier=%s contract=%d sunMap=%d cascades=%d "
		"pcf=%d bias=%d fade=%d stencil=%d cluster=%d legacy=%d route=%s",
		s->styleName, s->style,
		s->explicitStyle ? "" : "(auto)",
		ShadowSys_TierName(s->costTier),
		s->useContract, s->useSunMap, s->sunCascades,
		s->pcfQuality, s->useBiasModel, s->decalFade,
		s->useStencilVolume, s->clusterShadowTier, s->legacy,
		route ? route : "-");
}

// ---------------------------------------------------------------------------
// [ShadowParity] - vanilla-parity proof for the default profile.
// Throttled (own 2 s tag) + change-gated + hard cap, same shape as
// ShadowSys_Receipt. One line answers the three questions the parity lane
// has to prove without a screenshot:
//   alpha      the pinned darkness scale (1.000 = vanilla law, every row)
//   crgba50    the EXECUTABLE's own composite alpha for the vanilla CRGBA
//              seed 0x32 at the live timecycle strength (shadows.cpp
//              Shadows_AlphaForDraw = `(crgba * [0xB7C4E8]) >> 8`, exe
//              0x711642-0x71165B). The contract's darkness clamp
//              (shadowDarkness, default 50 -> max byte 127) only ever LOWERS
//              that byte, so `clamp=0` proves the composite is byte-identical
//              to the executable today. Shipped timecyc.dat spans
//              m_nShadowStrength 50..236 -> crgba50 9..46, far under 127.
//   bias/lift/slope/zoff  the decal placement state: vanilla is the PC
//              constant 0.06 and the 13-site patch is only installed when
//              shadowBiasModel=1 or fixShadows=1 (shadows.cpp:1387), so
//              bias=0 is byte-identical vanilla placement.
//   pin        Lights_DirPinMode(): 0 none, 1 cutscene canonical,
//              2 gameplay pDirect pin (0.5 x DirectionalLightColourForFrame
//              = the vanilla map-object class, light-fmult-pin.md).
// ---------------------------------------------------------------------------
void
ShadowSys_ParityReceipt(const ShadowStack *s, const char *route)
{
	static unsigned int s_last = 0xFFFFFFFFu;
	static int s_logged = 0;
	unsigned int sig;
	unsigned crgba50;
	int darkness;
	int clampEngaged;

	if(!s)
		return;
	darkness = config ? ssClamp(config->shadowDarkness, 0, 100) : 50;
	// Same dword read the executable does at 0x711644 (see shadows.cpp
	// shadowStrengthRaw): CTimeCycle::m_CurrentColours.m_nShadowStrength.
	crgba50 = Shadows_AlphaForDraw(0x32);
	clampEngaged = (crgba50 > (unsigned)((darkness * 255) / 100)) ? 1 : 0;

	sig = (unsigned int)s->style
	    | ((unsigned int)(int)(s->alphaScale * 1000.0f) << 4)
	    | ((unsigned int)s->pcfQuality << 16)
	    | ((unsigned int)darkness << 18)
	    | ((unsigned int)crgba50 << 24);
	if(sig == s_last && s_logged > 0)
		return;
	if(!dbglog_throttle("ShadowParity") && s_logged > 0)
		return;
	if(s_logged >= 8)
		return;
	s_last = sig;
	s_logged++;
	Shadows_Receiptf(NULL,
		"[ShadowParity] style=%s(%d) alpha=%.3f pcf=%d "
		"crgba50=%u strength=0x%X darkness=%d clamp=%d "
		"bias=%d lift=%.3f slope=%.3f zoff=0.060 pin=%d legacy=%d route=%s",
		s->styleName, s->style, s->alphaScale, s->pcfQuality,
		crgba50, *(const unsigned int*)0xB7C4E8, darkness, clampEngaged,
		config ? (config->shadowBiasModel ? 1 : 0) : 0,
		config ? config->shadowBiasLift : 1.0f,
		config ? config->shadowBiasSlope : 1.0f,
		Lights_DirPinMode(), s->legacy, route ? route : "-");
}
