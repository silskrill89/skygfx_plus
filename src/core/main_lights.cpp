// main_lights.cpp - role "lights", split out of main.cpp.
// Function bodies unchanged; only file placement and, where a symbol
// crosses a TU, its linkage changed. Shared declarations:
// main_internal.h.
#include "main_internal.h"

uint8 *ambRed = (uint8*)0xB7C3C8;
uint8 *ambGreen = (uint8*)0xB7C310;
uint8 *ambBlue = (uint8*)0xB7C258;

void (*SetLightsWithTimeOfDayColour_orig)(RpWorld*);
// NOTE (cutscene-light audit): this wrapper is currently NOT wired - no
// InterceptCall/caller exists in src (the upstream hook was commented out;
// weather_dir.cpp/weather_sun.cpp own pDirect today). The 184-byte memsets
// below (the CTimeCycle ambient column tables at 0xB7C258/0xB7C310/0xB7C3C8)
// therefore run zero times at runtime and cannot flicker cutscene lighting.
// The zero/0xFF (F5) reset is the upstream skygfx behaviour; kept intact so a
// future re-wire does not silently change it. If it is ever wired: it would
// zero the ambient columns every call before orig rebuilds them - do not
// re-wire without re-verifying that column is recomputed by orig.
void
SetLightsWithTimeOfDayColour(RpWorld *world)
{
	if(GetAsyncKeyState(VK_F5) & 0x8000){
		memset(ambRed, 0xFF, 184);
		memset(ambGreen, 0xFF, 184);
		memset(ambBlue, 0xFF, 184);
	}else{
		memset(ambRed, 0, 184);
		memset(ambGreen, 0, 184);
		memset(ambBlue, 0, 184);
	}
	if(SetLightsWithTimeOfDayColour_orig)
		SetLightsWithTimeOfDayColour_orig(world);
	else if(dbglog_first("lights_set_null_orig"))
		dbglog("[Lights] SetLightsWithTimeOfDayColour: original callback is NULL - skipped");

	// Multiplied by 1.5 on mobile
	if(config && config->pipeline == PIPELINE_MOBILE){
		float mult = 1.5f;

		AmbientLightColourForFrame_PedsCarsAndObjects.red = clamp(AmbientLightColourForFrame_PedsCarsAndObjects.red*mult, 1.0f);
		AmbientLightColourForFrame_PedsCarsAndObjects.green = clamp(AmbientLightColourForFrame_PedsCarsAndObjects.green*mult, 1.0f);
		AmbientLightColourForFrame_PedsCarsAndObjects.blue = clamp(AmbientLightColourForFrame_PedsCarsAndObjects.blue*mult, 1.0f);

		DirectionalLightColourForFrame.red = clamp(DirectionalLightColourForFrame.red*mult, 1.0f);
		DirectionalLightColourForFrame.green = clamp(DirectionalLightColourForFrame.green*mult, 1.0f);
		DirectionalLightColourForFrame.blue = clamp(DirectionalLightColourForFrame.blue*mult, 1.0f);
		if(pDirect)
			RpLightSetColor(pDirect, &DirectionalLightColourForFrame);
	}
}

WRAPPER void CVehicle__DoSunGlare(void *this_) { EAXJMP(0x6DD6F0); }

// MASM-usable offset of the appended cutscene-glare toggle (enum = equate).
enum { kOffCutsceneGlareFix = offsetof(Config, cutsceneGlareFix) };

// [SunGlare] receipt for doglare(): the cutscene/master-glare decision plus
// the D3D9 depth-test state live at the call site (CVehicle::Render,
// 0x6ABCFD). zen/zf are D3DRS_ZENABLE / D3DRS_ZFUNC as the device reports
// them; -1 means the device or the read was unavailable (never a fake 0,
// which would read as "z-test off"). Throttled: CVehicle::Render runs for
// every vehicle every frame.
void
SunGlare_Receipt(void)
{
	int zen = -1, zf = -1;
	if(d3d9device){
		DWORD v = 0;
		if(SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZENABLE, &v))) zen = (int)v;
		if(SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZFUNC, &v))) zf = (int)v;
	}
	if(dbglog_throttle("sunglare"))
		dbglog("[SunGlare] cutscene=%d doglare=%d zen=%d zf=%d",
		       (int)CCutsceneMgr__ms_running, config ? (int)config->doglare : -1, zen, zf);
}

void __declspec(naked) doglare(void)
{
	_asm {
		mov	ecx, [config]
		test	ecx, ecx
		je	drawglare
		cmp	[ecx+12], 0	// doglare
		jle	noglare
		// PARITY-5 cutscene glare fix. skygfx.h contract: 0 = vanilla PC
		// behaviour (draw the glare in cutscenes too), 1 = the fix (skip
		// it while CCutsceneMgr::ms_running). The open-world path is
		// unchanged: cutscene=0 always draws.
		cmp	dword ptr [ecx+kOffCutsceneGlareFix], 0
		je	drawglare
		push	eax
		mov	eax, 0B5F851h	// CCutsceneMgr::ms_running (gta.cpp)
		cmp	byte ptr [eax], 0
		pop	eax
		jne	noglare
	drawglare:
		pushad
		call	SunGlare_Receipt
		popad
		mov	ecx,esi
		call	CVehicle__DoSunGlare
	noglare:
		mov     [esp+0D4h], edi
		push	6ABD04h
		retn
	}
}

struct PointLight
{
	RwV3d pos;
	RwV3d dir;
	float radius;
	float color[3];
	void *attachedTo;
	char type;
	char fogType;
	char generateExtraShadows;
	char pad;
};

PointLight *pointLights = (PointLight*)0xC3F0E0;

WRAPPER void
CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_orig(float x, float y, float z, float a4, float a5, RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, int a10, float a11, RwUInt8 alpha) { EAXJMP(0x70E780); }

int currentLight;

// Point-light sprite colour: mult*colour+add can exceed 255. A plain
// float->RwUInt8 assignment wraps (256 -> 0), which turned the lamp cones
// opaque yellow/blue and detached the lamp heads. Saturate instead: the
// intended brightening is kept while the result fits, and clamps past 255.
// NaN and negatives fall to 0 (SM3.0 / no NaN propagation into a byte).
static RwUInt8 pointLightSat(float v)
{
	if(!(v > 0.0f)) return 0;
	if(v >= 255.0f) return 255;
	return (RwUInt8)v;
}

// Registry colour channel clamp: the entry documents floats 0..1 (PRE-0xFF
// clamp). A corrupted/out-of-range channel multiplied by the 0..255 intensity
// would saturate the byte to 255 (white) in that channel; clamping the INPUT
// keeps authored [0..1] values bit-identical while rejecting overflow, and
// NaN/negatives fall to 0 (never propagate into the multiply).
static float pointLightColorClamp(float v)
{
	if(!(v > 0.0f)) return 0.0f;
	if(v > 1.0f) return 1.0f;
	return v;
}

// ===========================================================================
// [PtLightWhite] bounded receipt (white-out discriminator for the glow dots).
// Emitted ONLY when this submit is white-hot: all three raw channels clip to
// 255 (sat=(255,255,255)), the submitted RGB reaches near-white through the
// additive premultiply, or the ABI intensity f overflowed the 0..255 byte
// range and was clamped. Hard-capped to the first 16 lines of the run (plus a
// 2 s throttle slot so a single burst cannot burn the cap), POD statics only,
// render thread only. Reads only - never changes the draw.
// ===========================================================================
enum { PT_LIGHT_WHITE_RECEIPT_MAX = 16 };
static int s_ptLightWhiteCount = 0;

static void
pointLightWhiteReceipt(int idx, bool inRange, int numLights, int fRaw,
                       int fA, float mult, float add, float rawR, float rawG,
                       float rawB, RwUInt8 sr, RwUInt8 sg, RwUInt8 sb,
                       RwUInt8 pr, RwUInt8 pg, RwUInt8 pb,
                       bool additive, float intensity, bool fClamped,
                       bool satWhite)
{
	if(s_ptLightWhiteCount >= PT_LIGHT_WHITE_RECEIPT_MAX)
		return;
	if(!dbglog_throttle("ptlight_white"))
		return;
	const int n = ++s_ptLightWhiteCount;
	dbglog("[PtLightWhite] n=%d/%d idx=%d inRange=%d n=%d fRaw=%d fA=%d "
	       "fClamp=%d mult=%.1f add=%.1f raw=(%.1f,%.1f,%.1f) "
	       "sat=(%u,%u,%u) out=(%u,%u,%u) additive=%d a=%.3f satWhite=%d",
	       n, (int)PT_LIGHT_WHITE_RECEIPT_MAX, idx, inRange ? 1 : 0,
	       numLights, fRaw, fA, fClamped ? 1 : 0, mult, add,
	       rawR, rawG, rawB,
	       (unsigned)sr, (unsigned)sg, (unsigned)sb,
	       (unsigned)pr, (unsigned)pg, (unsigned)pb,
	       additive ? 1 : 0, intensity, satWhite ? 1 : 0);
}

// ===========================================================================
// [SpriteQuad] point-light receipt (class-E diagnostic: giant flat saturated
// yellow/blue/orange sprite quads and flat squares where radial coronas
// should be).
//
// Submitted by the 0x700B6B wrapper (CPointLights::Render glow dots / fog
// puffs -> CSprite::RenderBufferedOneXLUSprite_Rotate_Aspect 0x70E780). a4/a5
// are the sprite width/height in pixels at this call: CPointLights::
// RenderFogEffect scales them through CalcScreenCoors (0x70CE30; w/h pointer
// scaling at 0x70CEAD-0x70CF0E) and the fog-size table at 0x8D5068, so
// half of max(|w|,|h|) is the quad half-size in pixels. Vanilla has NO upper
// cap on w/h (docs/reports/ground-light-pool.md), so NO clamp is applied
// here - only the receipt value is saturated (receipt-only, never the draw).
//
// One bounded line per ~5 s aggregating every submit in the interval:
//   [SpriteQuad] tag=ptlight count=<quads> maxSize=<n>px s0Bound=<0|1>
//                texSize=<w>x<h> col=(r,g,b,a)
// count = point-light sprites submitted in the interval; maxSize = largest
// quad half-size (px); s0Bound/texSize = raw device stage-0 texture at emit;
// col = the premultiplied RGB + alpha the wrapper actually submitted for the
// largest quad seen. POD statics only, render thread only.
// ===========================================================================
static double s_quadPtLastEmitMs;
static unsigned s_quadPtCount;
static unsigned s_quadPtMaxHalfPx;
static RwUInt8 s_quadPtColR, s_quadPtColG, s_quadPtColB, s_quadPtColA;

static void
spriteQuadStage0Device(int *s0Bound, int *texW, int *texH)
{
	*s0Bound = 0;
	*texW = 0;
	*texH = 0;
	if(!d3d9device)
		return;
	IDirect3DBaseTexture9 *base = NULL;
	__try{
		if(SUCCEEDED(d3d9device->GetTexture(0, &base)) && base){
			// Only a 2D texture exposes IDirect3DTexture9::GetLevelDesc at the
			// cast vtable slot; a cube/volume base at stage 0 would dispatch
			// through the wrong vtable entry. Type-check before the cast.
			if(base->GetType() == D3DRTYPE_TEXTURE){
				D3DSURFACE_DESC sd;
				if(SUCCEEDED(((IDirect3DTexture9*)base)->GetLevelDesc(0, &sd))){
					*texW = (int)sd.Width;
					*texH = (int)sd.Height;
				}
			}
			*s0Bound = 1;
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		*s0Bound = 0;
		*texW = 0;
		*texH = 0;
	}
	if(base)
		base->Release();	// GetTexture AddRef'd once
}

static unsigned
spriteQuadHalfPx(float w, float h)
{
	const float aw = w < 0.0f ? -w : w;
	const float ah = h < 0.0f ? -h : h;
	float m = aw > ah ? aw : ah;
	// NaN fails every comparison -> 0; +inf / huge saturates the receipt only.
	if(!(m < 2000000.0f))
		m = 2000000.0f;
	return (unsigned)(m * 0.5f);
}

static void
pointLightQuadReceipt(float w, float h, RwUInt8 r, RwUInt8 g, RwUInt8 b, RwUInt8 a)
{
	const unsigned halfPx = spriteQuadHalfPx(w, h);
	if(s_quadPtCount < 0x7FFFFFFFu)
		s_quadPtCount++;
	if(halfPx >= s_quadPtMaxHalfPx){
		s_quadPtMaxHalfPx = halfPx;
		s_quadPtColR = r;
		s_quadPtColG = g;
		s_quadPtColB = b;
		s_quadPtColA = a;
	}
	const double now = perfNow();
	if(s_quadPtLastEmitMs != 0.0 && now - s_quadPtLastEmitMs < 5000.0)
		return;
	int s0Bound = 0, tw = 0, th = 0;
	spriteQuadStage0Device(&s0Bound, &tw, &th);
	dbglog("[SpriteQuad] tag=ptlight count=%u maxSize=%upx s0Bound=%d "
	       "texSize=%dx%d col=(%u,%u,%u,%u)",
	       s_quadPtCount, s_quadPtMaxHalfPx, s0Bound, tw, th,
	       (unsigned)s_quadPtColR, (unsigned)s_quadPtColG,
	       (unsigned)s_quadPtColB, (unsigned)s_quadPtColA);
	s_quadPtCount = 0;
	s_quadPtMaxHalfPx = 0;
	s_quadPtLastEmitMs = now;
}

void
CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect(float x, float y, float z, float a4, float a5, RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, int a10, float a11, RwUInt8 alpha)
{
	// W6 (docs/reports/legacy-faithful-plan.md §2.4): legacyFaithful forwards
	// the caller's ftol colour/intensity verbatim - no registry recompute, no
	// additive premultiply (vanilla passes them straight into the ONE/ONE
	// blend at 0x700B6B).
	if(config != NULL && config->legacyFaithful != 0){
		if(CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_orig)
			CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_orig(x, y, z, a4, a5, r, g, b, f, a10, a11, alpha);
		return;
	}
	_asm mov [currentLight], esi
	// f is the sprite's own vertex alpha/intensity: the orig packs it into the
	// IntRGBA vertex colour (the separate alpha argument is the texture alpha).
	// 0 is a legitimate intensity - it is the fade-out end of the cone/glow
	// gradient - so it must pass through unchanged: under additive blending a
	// 0-intensity sprite contributes nothing, and forcing 0xFF made every
	// rim/tip vertex fully opaque (the solid yellow cone). Vanilla/upstream
	// SkyGFX pass f straight through. The only values that cannot be an
	// intensity are a negative one (the orig would wrap it into an arbitrary
	// byte) and one above 255: the ABI is RwInt16, so 256..32767 multiplied
	// the colour past white and saturated every channel (white-hot glow dots),
	// and the orig would byte-wrap it. Clamp to the byte range: 0..255 pass
	// through bit-identically, <0 keeps the old opaque fallback, >255
	// saturates at 255 ([PtLightWhite] receipts the event).
	const bool fClamped = f < 0 || f > 255;
	RwInt16 fAlpha = f < 0 ? (RwInt16)0xFF : (f > 255 ? (RwInt16)255 : f);
	// The colour multiplier is the SAME intensity the game used for this
	// sprite: CPointLights::RenderFogEffect computes one per-puff value X and
	// passes (uint8)(X*lightcolour) as r/g/b and (int16)X as f (the four ftol
	// pushes at 0x700B09/B19/B29/B4B are ftol(X), ftol(X*col2), ftol(X*col1),
	// ftol(X*col0); the first of them is the f slot, the 9th cdecl dword
	// = [esp+0x20] at the 0x700B6B call, [esp+0x24] in this wrapper's frame).
	// The old [ebp+0x48] read was never X: ebp at that call is a loop-bound
	// GPR whose low 16 bits were overwritten by the puff hash
	// (lea ebp,[eax+2] @0x7008EF, mov bp,ax @0x70096F, movsx edi,bp
	// @0x700AB2), so through the shield's saved-ebp slot it only ever
	// resolved to that leftover - a denormal or NaN, never a multiplier.
	float mult = (float)fAlpha;
	// esi (captured into currentLight) is a BYTE OFFSET into the 0xC3F0E0
	// point-light registry, NOT an address. Proved from gta_sa.exe:
	//   xor esi,esi        @0x7002EC  (start at entry 0)
	//   add esi,0x30       @0x700BB4  (advance one 0x30-byte entry)
	//   [esi + 0xc3f104]   @0x700B03  (0xC3F0E0 + 0x24 = color[2])
	// The earlier range check compared esi against 0xC3F0E0 as if it were a
	// pointer, so it was always false, `light` always fell back to the neutral
	// entry, and every point-light sprite collapsed to flat grey 16.
	int lightOffset = currentLight;
	int lightIndex = lightOffset / (int)sizeof(PointLight);
	// Bound the OFFSET (it is a multiple of the 0x30 stride): the entry index
	// must be within the live count (CPointLights::NumOfLights at 0xC3F0D0,
	// cap 32) and the offset within the registry cap 32*0x30 = 0x600. An
	// untrusted count (outside 0..32) falls back to the cap.
	int numLights = *(const int*)0xC3F0D0;
	if(numLights < 0 || numLights > 32) numLights = 32;
	bool lightInRange = lightOffset >= 0 &&
	                    lightOffset <= (numLights - 1) * (int)sizeof(PointLight) &&
	                    lightOffset < 32 * (int)sizeof(PointLight);
	PointLight neutralLight = { {0,0,0}, {0,0,0}, 0.f, {0.f,0.f,0.f}, 0, 0, 0, 0, 0 };
	const PointLight *light = lightInRange ? &pointLights[lightIndex] : &neutralLight;

	// Intensity factor for the additive premultiply below. fAlpha is a
	// byte-range intensity but the ABI is RwInt16, so clamp the factor: a
	// value > 1 would brighten past the saturated colour instead of fading.
	float intensity = (float)fAlpha * (1.0f / 255.0f);
	if(intensity > 1.0f) intensity = 1.0f;
	// Is the draw actually additive ONE/ONE? Read the raster state the draw
	// will use. The corona shield pins ONE/ONE right before this wrapper runs
	// (statecontract SP_AdditiveGlow) and vanilla CPointLights sets the same
	// pair, so this is the authored additive pair, not a guess. A missing
	// device or a failed read keeps additive=false - the old path.
	bool additive = false;
	if(d3d9device){
		DWORD blendEn = 0, srcB = 0, dstB = 0;
		additive = SUCCEEDED(d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blendEn)) && blendEn != 0 &&
		           SUCCEEDED(d3d9device->GetRenderState(D3DRS_SRCBLEND, &srcB)) && srcB == (DWORD)D3DBLEND_ONE &&
		           SUCCEEDED(d3d9device->GetRenderState(D3DRS_DESTBLEND, &dstB)) && dstB == (DWORD)D3DBLEND_ONE;
	}
	float add = light->fogType == 1 ? 0.0f : 16.0f;
	// Registry colour inputs: clamp to the documented 0..1 float range before
	// the mult*colour multiply (authored values unchanged; overflow/NaN from a
	// corrupt entry cannot white out the sprite).
	const float colR = pointLightColorClamp(light->color[0]);
	const float colG = pointLightColorClamp(light->color[1]);
	const float colB = pointLightColorClamp(light->color[2]);
	// Alpha-weighted bias: the flat +16 lift was tuned for the opaque core, but
	// on the low-alpha cone rim it only pastels and oversizes the glow. Scale it
	// by the sprite's own alpha so the lift fades out with the glow - EXCEPT in
	// the additive case below, where the whole colour (bias included) is
	// premultiplied once, so scaling the bias here too would fade it as
	// alpha^2. Every other blend mode keeps the old single alpha scale.
	add *= additive ? 1.0f : intensity;
	float rawR = mult*colR+add;
	float rawG = mult*colG+add;
	float rawB = mult*colB+add;
	r = pointLightSat(rawR);
	g = pointLightSat(rawG);
	b = pointLightSat(rawB);
	// RAGE's additive sprite pass does `color.xyz = opacity*color.xyz;
	// color.w = 1` (ptfx_sprite.fx:1583-1587): the additive colour is
	// premultiplied by its opacity. Fixed-function ONE/ONE adds full RGB and
	// ignores source alpha, so without this the glow's intensity gradient (f)
	// adds at full strength - the opaque brown/yellow squares and cones.
	// Premultiply here, in this ONE place, after the saturate (the clamp still
	// bounds the colour before it is faded). The alpha channel is deliberately
	// left as fAlpha: ONE/ONE never uses source alpha for RGB, the alpha test
	// consumes it before the blend, and against the already-opaque world
	// destination the blend saturates alpha to 1 exactly like RAGE's w=1 -
	// while keeping the rim gradient that forcing 0xFF would discard.
	RwUInt8 pr = r, pg = g, pb = b;
	if(additive){
		pr = (RwUInt8)((float)r * intensity + 0.5f);
		pg = (RwUInt8)((float)g * intensity + 0.5f);
		pb = (RwUInt8)((float)b * intensity + 0.5f);
	}
	// [PtLightWhite] bounded receipt: only a white-hot submit is logged (all
	// three raw channels clip to 255, the submitted RGB is near-white, or the
	// intensity f overflowed 0..255 and was clamped). Reads only.
	{
		const bool satWhite = (rawR >= 255.0f && rawG >= 255.0f && rawB >= 255.0f);
		const bool outWhite = ((unsigned)pr >= 250u && (unsigned)pg >= 250u &&
		                       (unsigned)pb >= 250u);
		if(fClamped || satWhite || outWhite)
			pointLightWhiteReceipt(lightIndex, lightInRange, numLights,
				(int)f, (int)fAlpha, mult, add, rawR, rawG, rawB,
				r, g, b, pr, pg, pb, additive, intensity, fClamped, satWhite);
	}
	// P1 (ptlight_col): rgba in/out, mult, colour, f. inRange is the OFFSET
	// verdict above (live count, cap 32 entries of 48 bytes at 0xC3F0E0), so
	// an offset past the active lights or the registry is exactly the
	// bad-index case this probe must expose.
	// Own throttle tag (halo_mult_src), not halo_mult: the shield's
	// [HaloMult] line in coronaShield.cpp still owns that slot and prints the
	// raw caller ebp; this line prints the CORRECTED multiplier and its source.
	if(dbglog_throttle("halo_mult_src")){
		dbglog("[HaloMult] mult=%.3f src=intensity fRaw=%d fA=%d "
		       "(caller ebp+0x48 no longer read)",
		       mult, (int)f, (int)fAlpha);
	}
	if(dbglog_throttle("ptlight_col")){
		int idx = lightIndex;
		bool inR = lightInRange;
		dbglog("[PtLightCol] off=0x%X idx=%d n=%d inRange=%d mult=%.3f col=(%.3f,%.3f,%.3f) fog=%d "
		       "fRaw=%d fA=%d alphaArg=%u add=%.2f raw=(%.1f,%.1f,%.1f) sat=(%u,%u,%u) "
		       "additive=%d a=%.3f out=(%u,%u,%u)",
		       lightOffset, idx, numLights, inR ? 1 : 0, mult,
		       inR?pointLights[idx].color[0]:-1.f, inR?pointLights[idx].color[1]:-1.f,
		       inR?pointLights[idx].color[2]:-1.f, inR?(int)pointLights[idx].fogType:-1,
		       (int)f, (int)fAlpha, (unsigned)alpha, add,
		       rawR, rawG, rawB, (unsigned)r, (unsigned)g, (unsigned)b,
		       additive ? 1 : 0, intensity, (unsigned)pr, (unsigned)pg, (unsigned)pb);
	}
	pointLightQuadReceipt(a4, a5, pr, pg, pb,
	                      (RwUInt8)(fAlpha < 0 ? 0 : (fAlpha > 255 ? 255 : fAlpha)));
	if(CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_orig)
		CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_orig(x, y, z, a4, a5, pr, pg, pb, fAlpha, a10, a11, alpha);
	else if(dbglog_first("ptlight_null_orig"))
		dbglog("[PtLight] sprite wrapper: original callback is NULL - draw skipped");
}

// ===========================================================================
// [CutsceneLight] canonical per-frame cutscene light state
// (intro-flash lane 3, docs/reports/intro-flash-lighting-plan.md section 4).
//
// Root cause: during a cutscene the game rewrites the GLOBAL pDirect
// colour/flags/heading and the pAmbient colour PER ENTITY DRAW:
//   SetLightColoursForPedsCarsAndObjects (0x735D90) scales both lights by the
//   per-entity fMult (0.35..1.0 -> a 2.8x colour spread),
//   RemoveLighting -> SetAmbientColours (0x735D30) + DeActivateDirectional
//   (0x735C70) leaves the direct light OFF between entities and swaps the
//   ambient base (world vs object ambient -> 3-state),
// and the interior-sun bracket vs the clock sun hand pDirect TWO headings
// that alternate between draws. FFP draws compute
// I = ambient + dot(N, dir)*directColour per atomic, so every cutscene
// object strobes in brightness AND shading direction ("crazy flashing
// lights"); the PBR pipes read pDirect live per draw and strobe with it.
//
// Fix: ONE canonical light state, derived once per CTimeCycle::Update tick
// (CutsceneLight_FrameBegin, called from main_scene.cpp) and enforced at the
// game's own per-entity lighting choke points by three byte-verified
// fail-closed entry hooks (below). Gameplay (gate closed) and legacyFaithful
// never run the cutscene canonical pin: every detour tail-calls the byte-exact
// original through a re-based prologue trampoline. (Since the light-fmult-pin
// lane, gameplay then applies the [DirPin] pDirect COLOUR ONLY - see below -
// so world draws stop sampling the per-entity fMult swing; pAmbient, flags
// and heading keep their vanilla gameplay owners.)
//
// Canonical state (plan section 4.1):
//   dirCol = 0.5 x DirectionalLightColourForFrame  -> the 0.498 modal class.
//            NEVER 1.0x: the 0.996 raise is the documented whiteout
//            (chars_ambient.cpp:478-483, cutscene-whiteout-lightfix.md).
//   dirAt  = ONE heading per frame, taken from the interior-sun bracket
//            output: bracket override active -> its near-vertical direction
//            (-0.02,-0.02,1.00) class; else -m_VectorToSun[idx] (the clock
//            sun entry the game itself consumes this tick). Kills the
//            vertical <-> sun per-draw flip while keeping interior
//            cutscenes on the same heading the bracket feeds the shadows.
//   flags  = rpLIGHTLIGHTATOMICS stays ON; DeActivateDirectional between
//            entities cannot leave the light off.
//   ambCol = max(GetTimecycleAmbientPBR(), PipelineAmbientFrozenGameAmbient())
//            = the exact value the existing span pin writes
//            (chars_ambient.cpp:703-717), so both layers agree and
//            compare-before-write stays at zero redundant writes.
// All colour writes go through RpLightSetColor (0x751A90) so the RW dirty
// flag is set only on a real change. POD statics only, no per-frame heap.
//
// Cross-TU contract (other lanes' spans stay assert-only):
//   bool CutsceneLight_GateActive(void);          // cutscene gate (sticky)
//   void CutsceneLight_FrameBegin(void);          // per-tick derive
//   void CutsceneLight_Enforce(const char *tag);  // compare-before-write pin
//   void CutsceneLights_InstallHooks(void);       // byte-verified install
// ===========================================================================

extern RwRGBAReal PipelineAmbientFrozenGameAmbient(void);
extern bool InteriorShadows_SunOverrideActive(void);

typedef void (__cdecl *ClsVoidFn)(void);
typedef void (__cdecl *ClsMultFn)(float);

// 0.5x of the game per-frame scalar -> 0.498 when the scalar is the 0.996
// illumination class (the modal [PedDirect] value). NEVER 1.0: 0.996 raw is
// the whiteout raise (plan section 4.5 rule 1).
static const float kClsDirFmult = 0.5f;
// ms_running is briefly false at cutscene subscene boundaries (measured
// 03:59:57.030 -> 03:59:57.419 = ~390 ms in the intro). A short sticky hold
// keeps the canonical state enforced across that gap (optional per the
// dispatch); after the hold the gate closes and gameplay is untouched.
static const double kClsStickyHoldMs = 750.0;
// Bounded receipts: 16 change-only detail lines + one 10 s summary.
static const int kClsReceiptMax = 16;
static const double kClsSumMs = 10000.0;
// "Significant" state movement threshold for stateChanges (plan acceptance:
// the smooth clock-sun drift must NOT count; |dframeAt| < 0.01/s).
static const float kClsStateEps = 0.02f;

// Near-vertical sun direction the interior bracket writes
// (interior_shadows.cpp:155, normalize(0.02,0.02,-1)); the light frame's at
// is -sunDir, hence (-0.019992,-0.019992,0.999600).
static const float kClsVerticalSun[3] = { 0.019992f, 0.019992f, -0.999600f };

// CTimeCycle sun ring (interior_shadows.cpp:92-96): m_VectorToSun[16] at
// 0xB7CA50, current slot at 0xB79FD0 masked with 0xF.
static const DWORD kVaSunVectors = 0xB7CA50;
static const DWORD kVaSunStoredIdx = 0xB79FD0;

struct ClsState
{
	float dirR, dirG, dirB;
	float atX, atY, atZ;
	float ambR, ambG, ambB;
	bool  valid;
};
static ClsState s_cls = {};

static bool   s_clsGateOn = false;
static bool   s_clsHaveTrueMs = false;
static double s_clsLastTrueMs = 0.0;

static int    s_clsLogCount = 0;
static const char *s_clsLastWriter = NULL;
static unsigned s_clsLastMask = 0;

static bool   s_clsSumValid = false;
static double s_clsSumLastMs = 0.0;
static unsigned s_clsCallsAcc = 0;
static unsigned s_clsWritesAcc = 0;
static unsigned s_clsStateAcc = 0;

static BYTE *s_clsTramp = NULL;
static ClsMultFn s_clsOrigSetLightColours = NULL;
static ClsVoidFn s_clsOrigSetAmbientColours = NULL;
static ClsVoidFn s_clsOrigDeActivateDirectional = NULL;

// ---- [DirPin] gameplay pDirect colour pin state (light-fmult-pin lane) -----
// Mode reported to [PipeLights] pin=<n>:
//   0 = no pin (legacyFaithful, or no pin applied yet)
//   1 = cutscene canonical pin (CutsceneLight_Enforce ran this call)
//   2 = gameplay pDirect colour pin (glpGameplayPin ran this call)
static int      s_glpMode = 0;
static unsigned s_glpPins = 0;      // gameplay pin calls since last receipt
static unsigned s_glpCorr = 0;      // colour writes the pin had to issue
static float    s_glpCol[3] = { 0.0f, 0.0f, 0.0f }; // last pinned colour
static int      s_glpSehLogged = 0;

// NaN and inf fold to 0 (chars_FiniteOrZero idiom); ordered compares reject
// both, so no value can poison the pin or the receipts.
static float
clsFiniteOrZero(float v)
{
	return (v > -1e30f && v < 1e30f) ? v : 0.0f;
}

static void
clsReceiptGate(const char *detail)
{
	if(s_clsLogCount >= kClsReceiptMax)
		return;
	s_clsLogCount++;
	dbglog("[CutsceneLight] n=%d/%d writer=gate %s col=(%.3f,%.3f,%.3f) dir=(%.3f,%.3f,%.3f) amb=(%.3f,%.3f,%.3f)",
	       s_clsLogCount, kClsReceiptMax, detail,
	       s_cls.dirR, s_cls.dirG, s_cls.dirB,
	       s_cls.atX, s_cls.atY, s_cls.atZ,
	       s_cls.ambR, s_cls.ambG, s_cls.ambB);
}

// Change-only detail line: same writer tag AND same fix mask as the previous
// line stays silent (steady state after the first pin = zero lines).
static void
clsReceiptWrite(const char *writer, unsigned mask, unsigned writes)
{
	if(s_clsLogCount >= kClsReceiptMax)
		return;
	if(writer == s_clsLastWriter && mask == s_clsLastMask)
		return;
	s_clsLastWriter = writer;
	s_clsLastMask = mask;
	s_clsLogCount++;
	dbglog("[CutsceneLight] n=%d/%d writer=%s mask=0x%X w=%u col=(%.3f,%.3f,%.3f) dir=(%.3f,%.3f,%.3f) amb=(%.3f,%.3f,%.3f)",
	       s_clsLogCount, kClsReceiptMax, writer ? writer : "?", mask, writes,
	       s_cls.dirR, s_cls.dirG, s_cls.dirB,
	       s_cls.atX, s_cls.atY, s_cls.atZ,
	       s_cls.ambR, s_cls.ambG, s_cls.ambB);
}

// Quiet-window rule (coronaShield.cpp:1101): no line without activity. One
// summary per 10 s of active enforcement; a fully quiet window is silence.
static void
clsSummaryMaybe(void)
{
	const double now = perfNow();
	if(!s_clsSumValid){
		s_clsSumValid = true;
		s_clsSumLastMs = now;
		return;
	}
	if(now - s_clsSumLastMs < kClsSumMs)
		return;
	s_clsSumLastMs = now;
	if(s_clsCallsAcc == 0 && s_clsWritesAcc == 0 && s_clsStateAcc == 0)
		return;
	dbglog("[CutsceneLightSum] n=%u writes=%u stateChanges=%u col=(%.3f,%.3f,%.3f) dir=(%.3f,%.3f,%.3f) amb=(%.3f,%.3f,%.3f)",
	       s_clsCallsAcc, s_clsWritesAcc, s_clsStateAcc,
	       s_cls.dirR, s_cls.dirG, s_cls.dirB,
	       s_cls.atX, s_cls.atY, s_cls.atZ,
	       s_cls.ambR, s_cls.ambG, s_cls.ambB);
	s_clsCallsAcc = 0;
	s_clsWritesAcc = 0;
	s_clsStateAcc = 0;
}

// The cutscene gate: CCutsceneMgr__ms_running read FRESH every call (never
// cached), plus the optional short sticky hold across a subscene-boundary
// single-frame false. Independent of postfx_state (another lane owns it).
// legacyFaithful folds to false here so EVERY consumer (detours AND the
// weather_dir pDirect write) sees one gate and lf stays byte-identical;
// the only lf receipt is the single writer=gate lf=1 install line.
bool
CutsceneLight_GateActive(void)
{
	if(config && config->legacyFaithful != 0)
		return false;
	if(CCutsceneMgr__ms_running){
		if(!s_clsGateOn){
			s_clsGateOn = true;
			clsReceiptGate("cutscene=1");
		}
		s_clsLastTrueMs = perfNow();
		s_clsHaveTrueMs = true;
		return true;
	}
	if(s_clsHaveTrueMs && (perfNow() - s_clsLastTrueMs) <= kClsStickyHoldMs)
		return true;	// sticky latch across the subscene gap
	if(s_clsGateOn){
		s_clsGateOn = false;
		s_cls.valid = false;
		clsReceiptGate("cutscene=0");
	}
	return false;
}

// Read-only gate probe (NO side effects: no receipt, no sticky-state update,
// no s_cls.valid mutation). Diagnostics uses this so a logging tick can
// annotate raw light samples without fighting the gate's edge/hold logic.
bool
CutsceneLight_GateActivePeek(void)
{
	if(config && config->legacyFaithful != 0)
		return false;
	if(CCutsceneMgr__ms_running)
		return true;
	if(s_clsHaveTrueMs && (perfNow() - s_clsLastTrueMs) <= kClsStickyHoldMs)
		return true;
	return false;
}

// legacyFaithful is a complete no-op everywhere new (plan rule 2): the
// detours fall through to the byte-exact originals and no state is written.
static bool
clsGateWanted(void)
{
	if(config && config->legacyFaithful != 0)
		return false;
	return CutsceneLight_GateActive();
}

// Derive the canonical state ONCE per tick. Runs from
// CTimeCycleUpdate_InteriorSunHook right after the interior-sun bracket has
// decided (or skipped) its m_VectorToSun override - the derive CONSUMES that
// output and never writes the ring (plan rule 5).
static void
clsDerive(void)
{
	float dr = clsFiniteOrZero(DirectionalLightColourForFrame.red   * kClsDirFmult);
	float dg = clsFiniteOrZero(DirectionalLightColourForFrame.green * kClsDirFmult);
	float db = clsFiniteOrZero(DirectionalLightColourForFrame.blue  * kClsDirFmult);

	float ax, ay, az;
	if(InteriorShadows_SunOverrideActive()){
		ax = -kClsVerticalSun[0];
		ay = -kClsVerticalSun[1];
		az = -kClsVerticalSun[2];
	}else{
		const int idx = *(const int *)kVaSunStoredIdx & 0xF;
		const float *sun = (const float *)(kVaSunVectors + (DWORD)idx * 12);
		ax = -sun[0];
		ay = -sun[1];
		az = -sun[2];
	}
	// Heading guard: finite and non-degenerate (a zero heading collapses the
	// FFP diffuse term; a NaN poisons every dot product). On failure keep the
	// previous heading - stable beats arbitrary.
	{
		const float len2 = ax*ax + ay*ay + az*az;
		if(!(len2 > 1e-12f) || !(len2 < 1e12f)){
			if(s_cls.valid){
				ax = s_cls.atX; ay = s_cls.atY; az = s_cls.atZ;
			}else{
				ax = 0.0f; ay = 0.0f; az = 1.0f;
			}
		}
	}

	// Ambient: the exact span-pin formula (chars_ambient.cpp:703-717) so the
	// two layers write identical values and compare-before-write never
	// fights. Derived here once per tick; enforced per entity draw below.
	RwRGBAReal base = GetTimecycleAmbientPBR();
	RwRGBAReal gameAmb = PipelineAmbientFrozenGameAmbient();
	float ar = clsFiniteOrZero(base.red);
	float ag = clsFiniteOrZero(base.green);
	float ab = clsFiniteOrZero(base.blue);
	{
		const float gr = clsFiniteOrZero(gameAmb.red);
		const float gg = clsFiniteOrZero(gameAmb.green);
		const float gb = clsFiniteOrZero(gameAmb.blue);
		if(gr > ar) ar = gr;
		if(gg > ag) ag = gg;
		if(gb > ab) ab = gb;
	}

	// stateChanges counts only DISTINGUISHABLE movement (> kClsStateEps per
	// channel): the smooth clock-sun drift must read as stateChanges=0
	// (acceptance criteria 1-2 of the plan).
	unsigned significant = 0;
	if(s_cls.valid){
		if((dr > s_cls.dirR + kClsStateEps || dr < s_cls.dirR - kClsStateEps) ||
		   (dg > s_cls.dirG + kClsStateEps || dg < s_cls.dirG - kClsStateEps) ||
		   (db > s_cls.dirB + kClsStateEps || db < s_cls.dirB - kClsStateEps) ||
		   (ax > s_cls.atX + kClsStateEps || ax < s_cls.atX - kClsStateEps) ||
		   (ay > s_cls.atY + kClsStateEps || ay < s_cls.atY - kClsStateEps) ||
		   (az > s_cls.atZ + kClsStateEps || az < s_cls.atZ - kClsStateEps) ||
		   (ar > s_cls.ambR + kClsStateEps || ar < s_cls.ambR - kClsStateEps) ||
		   (ag > s_cls.ambG + kClsStateEps || ag < s_cls.ambG - kClsStateEps) ||
		   (ab > s_cls.ambB + kClsStateEps || ab < s_cls.ambB - kClsStateEps))
			significant = 1;
	}else
		significant = 1;

	s_cls.dirR = dr; s_cls.dirG = dg; s_cls.dirB = db;
	s_cls.atX = ax; s_cls.atY = ay; s_cls.atZ = az;
	s_cls.ambR = ar; s_cls.ambG = ag; s_cls.ambB = ab;
	s_cls.valid = true;

	if(significant){
		s_clsStateAcc++;
		clsReceiptWrite("begin", 0x20, 0);
	}
}

// Per-tick entry (main_scene.cpp): derive while the gate is on; during the
// sticky hold KEEP the frozen state (the subscene gap must not move it);
// invalidate once the gate has fully closed.
void
CutsceneLight_FrameBegin(void)
{
	if(config && config->legacyFaithful != 0)
		return;
	if(!CutsceneLight_GateActive()){
		s_cls.valid = false;
		return;
	}
	if(!CCutsceneMgr__ms_running)
		return;	// sticky hold: state stays frozen for the gap
	__try{
		clsDerive();
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("cutlight_derive_seh"))
			dbglog("[CutsceneLight] writer=begin derive SEH - keeping previous state");
	}
	clsSummaryMaybe();
}

// The pin: compare-before-write of pDirect colour (RpLightSetColor, dirty
// flag safe), pDirect flags (rpLIGHTLIGHTATOMICS ON), the light frame's at
// heading (one per frame; LTM field, the chars_ambient idiom) and the
// pAmbient colour. Steady state = ZERO writes. A fault leaves no
// half-applied poison: every value written is a canonical constant, so the
// next call simply re-asserts what is missing (self-healing, no debt to
// publish - there is no per-span restore to undo).
void
CutsceneLight_Enforce(const char *writer)
{
	if(!clsGateWanted())
		return;
	s_glpMode = 1;	// [PipeLights] pin=1: cutscene canonical pin governs
	if(!s_cls.valid){
		__try{
			clsDerive();
		}__except(EXCEPTION_EXECUTE_HANDLER){
			return;
		}
		if(!s_cls.valid)
			return;
	}
	unsigned writes = 0;
	unsigned mask = 0;
	__try{
		if(pDirect){
			RwRGBAReal live = pDirect->color;
			if(live.red != s_cls.dirR || live.green != s_cls.dirG || live.blue != s_cls.dirB){
				RwRGBAReal w;
				w.red = s_cls.dirR;
				w.green = s_cls.dirG;
				w.blue = s_cls.dirB;
				w.alpha = live.alpha;	// not an ambient channel; keep the game's
				RpLightSetColor(pDirect, &w);
				writes++;
				mask |= 0x1;
			}
			const RwUInt32 flags = (RwUInt32)RpLightGetFlags(pDirect);
			if(!(flags & rpLIGHTLIGHTATOMICS)){
				RpLightSetFlags(pDirect, flags | rpLIGHTLIGHTATOMICS);
				writes++;
				mask |= 0x2;
			}
			RwFrame *frame = RpLightGetFrame(pDirect);
			RwMatrix *ltm = frame ? RwFrameGetLTM(frame) : NULL;
			if(ltm){
				if(ltm->at.x != s_cls.atX || ltm->at.y != s_cls.atY || ltm->at.z != s_cls.atZ){
					ltm->at.x = s_cls.atX;
					ltm->at.y = s_cls.atY;
					ltm->at.z = s_cls.atZ;
					writes++;
					mask |= 0x4;
				}
			}
		}
		if(pAmbient){
			RwRGBAReal live = pAmbient->color;
			if(live.red != s_cls.ambR || live.green != s_cls.ambG || live.blue != s_cls.ambB){
				RwRGBAReal w;
				w.red = s_cls.ambR;
				w.green = s_cls.ambG;
				w.blue = s_cls.ambB;
				w.alpha = live.alpha;
				RpLightSetColor(pAmbient, &w);
				writes++;
				mask |= 0x8;
			}
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("cutlight_enforce_seh"))
			dbglog("[CutsceneLight] writer=%s enforce SEH - self-healing on next call",
			       writer ? writer : "?");
	}
	s_clsCallsAcc++;
	s_clsWritesAcc += writes;
	if(writes)
		clsReceiptWrite(writer, mask, writes);
	clsSummaryMaybe();
}

// ===========================================================================
// [DirPin] gameplay pDirect colour pin (light-fmult-pin lane, 2026-12-31)
//
// Root cause (docs/reports/aces20-official-alignment.md section 13.1,
// docs/reports/light-fmult-pin.md): gameplay world draws sample pDirect->color
// LIVE. The vanilla per-entity rewrite SetLightColoursForPedsCarsAndObjects
// (0x735D90) scales it by fMult:
//   physicals CRenderer::SetupLightingForEntity: fMult = (GetLightingFromCol
//              * 0.95 + 0.05) * generatedLightings  -> 0.05..1.0 (dusk ~0.10)
//   map objects CEntity::SetupLighting:          fMult = generatedLightings
//              * 0.5                                -> the 0.498 modal class
//   frame-start writers (SetLightsWithTimeOfDayColour + weather_dir
//              Weather_SyncDirectionalLight):      1.0 x scalar
// so pDirect alternates between 1.000 / 0.500 / 0.096-class values within one
// second and which class a draw observes depends on render order. Turning the
// camera reorders the frame -> whole-frame brightness jumps between discrete
// states ([PipeLights] col0 1.000 <-> 0.096 at dusk).
//
// Fix: the canonical cutscene light state (0.5 x DirectionalLightColourForFrame
// = the modal 0.498 class, already proven in cutscenes) becomes THE pDirect
// colour in gameplay too, applied at the game's own per-entity lighting choke
// points (0x735D90 setlcol, 0x735D30 setamb) AFTER the byte-exact original ran.
// Compare-before-write through RpLightSetColor (dirty-flag safe).
//   - Value is re-derived per call from the live timecycle scalar
//     DirectionalLightColourForFrame (CTimeCycle/weather_dir own it), so the
//     day/night cycle is preserved exactly; only the per-entity micro-swing
//     inside one moment is removed.
//   - Gameplay pins COLOUR ONLY: pAmbient (pipeline_ambient dwell),
//     rpLIGHTLIGHTATOMICS flags (vanilla Activate/DeActivate per entity) and
//     the sun-ring heading keep their vanilla gameplay owners. 0x735C70
//     DeActivateDirectional stays orig-only in gameplay.
//   - Cutscene path (gate active) is untouched: CutsceneLight_Enforce still
//     pins colour+flags+heading+ambient with its own receipts.
//   - legacyFaithful never reaches a write (byte-identical).
//   - SEH guarded; self-healing (next call re-asserts the canonical colour).
// ===========================================================================
int
Lights_DirPinMode(void)
{
	return s_glpMode;
}

// Throttled proof (own tag, 2 s): one line per window while the pin runs.
// pins = pin calls in the window, corr = colours the game had rewritten that
// the pin put back (the absorbed per-entity fMult swing).
static void
glpReceiptMaybe(void)
{
	// Cheap guard first: the choke points run per entity draw (hundreds per
	// frame), so only probe the throttle every 64th pin call.
	if((s_glpPins & 0x3F) != 0)
		return;
	if(!dbglog_throttle("dirpin"))
		return;
	dbglog("[DirPin] pin=1 mode=gameplay col=(%.3f,%.3f,%.3f) pins=%u corr=%u",
	       s_glpCol[0], s_glpCol[1], s_glpCol[2], s_glpPins, s_glpCorr);
	s_glpPins = 0;
	s_glpCorr = 0;
}

// Gameplay pDirect colour pin: pDirect->color := 0.5 x DirectionalLightColourForFrame
// (finite-guarded), compare-before-write. Colour ONLY (see banner above).
static void
glpGameplayPin(const char *writer)
{
	if(config && config->legacyFaithful != 0){
		s_glpMode = 0;
		return;
	}
	s_glpMode = 2;
	if(!pDirect)
		return;
	const float dr = clsFiniteOrZero(DirectionalLightColourForFrame.red   * kClsDirFmult);
	const float dg = clsFiniteOrZero(DirectionalLightColourForFrame.green * kClsDirFmult);
	const float db = clsFiniteOrZero(DirectionalLightColourForFrame.blue  * kClsDirFmult);
	s_glpCol[0] = dr; s_glpCol[1] = dg; s_glpCol[2] = db;
	s_glpPins++;
	__try{
		RwRGBAReal live = pDirect->color;
		if(live.red != dr || live.green != dg || live.blue != db){
			RwRGBAReal w;
			w.red = dr;
			w.green = dg;
			w.blue = db;
			w.alpha = live.alpha;	// game-owned; not a colour channel
			RpLightSetColor(pDirect, &w);
			s_glpCorr++;
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(!s_glpSehLogged){
			s_glpSehLogged = 1;
			dbglog("[DirPin] writer=%s enforce SEH - self-healing on next call",
			       writer ? writer : "?");
		}
	}
	glpReceiptMaybe();
}

// ---- byte-verified fail-closed function-entry detours ---------------------
//
// Prologue bytes verified 2026-12-26 against gta_sa.exe 1.0 US (md5
// 170b3a9108687b26da2d8901c6948a18; E:\games\gtasa_skygfx_plus\gta_sa.exe is
// byte-identical to E:\SDKs\gta_sa_1.0_hoodlum\GTA_SA.EXE) and cross-checked
// against E:\SDKs\gta-reversed\source\app\app_light.cpp semantics and
// E:\SDKs\gta-reversed\docs\hooks.csv:
//
//   0x735D90 SetLightColoursForPedsCarsAndObjects(float)   hooks.csv row
//     D9 05 C4 86 C8 00   fld dword ptr [0xC886C4]   ; DirectionalLightColourForFrame.red
//     6 bytes; a 5-byte hook jump splits this instruction, so the trampoline
//     replays the full 6 bytes and resumes at 0x735D96.
//   0x735D30 SetAmbientColours(void)                   hooks.csv "void" row
//     A1 E8 86 C8 00      mov eax, [0xC886E8]         ; pAmbient
//     5 bytes; trampoline replays 5 bytes and resumes at 0x735D35.
//   0x735C70 DeActivateDirectional                     hooks.csv row
//     E9 5A FF CC FF      jmp 0x405BCF                ; folded shared body
//     5 bytes; itself a rel32 tail-jump. The trampoline re-bases the
//     displacement so "orig" reaches the same folded body the vanilla call
//     reaches (Decode of the fold body is unnecessary: the bytes are
//     replayed, not re-implemented).
//
// Each site is exact-byte verified at install (VerifySiteBytes,
// main_hooks.cpp:357-375) before ANY write; on drift/unreadable memory the
// site stays byte-identical and that detour is simply not installed (fail
// closed, bounded receipt). Whatever is not installed degrades to the
// residual documented in docs/reports/intro-flash-exec-lighting.md.

static const DWORD kVaSetLightColours = 0x735D90;
static const DWORD kVaSetAmbientColours = 0x735D30;
static const DWORD kVaDeActivateDirectional = 0x735C70;

static const BYTE kProSetLightColours[] = { 0xD9,0x05,0xC4,0x86,0xC8,0x00 };
static const BYTE kProSetAmbientColours[] = { 0xA1,0xE8,0x86,0xC8,0x00 };
static const BYTE kProDeActivateDirectional[] = { 0xE9,0x5A,0xFF,0xCC,0xFF };

// 0x735D90 detour: call the byte-exact original, then pin. Every entity draw
// (physicals CRenderer::SetupLightingForEntity and map objects
// CEntity::SetupLighting) lands here, so the canonical colour/heading/flags
// win over whatever fMult the per-entity path computed. Cutscene: full
// canonical state (Enforce). Gameplay: [DirPin] pDirect colour only
// (glpGameplayPin), which removes the per-entity fMult swing. legacyFaithful:
// original only.
static void __cdecl
CutsceneLight_SetLightColours_hook(float fMult)
{
	ClsMultFn orig = s_clsOrigSetLightColours;
	if(!clsGateWanted()){
		if(orig) orig(fMult);
		glpGameplayPin("setlcol");
		return;
	}
	if(orig) orig(fMult);
	CutsceneLight_Enforce("setlcol");
}

// 0x735D30 detour: orig writes the WORLD ambient, then the pin writes the
// canonical value (kills the world-ambient vs object-ambient 3-state at
// RemoveLighting). Gameplay: orig only for pAmbient (pipeline_ambient owns
// it), then [DirPin] re-asserts the canonical pDirect colour so the render
// passes that start with SetAmbientColours (RenderRoads,
// RenderFadingInEntities, RenderFadingInUnderwaterEntities) also sample the
// ONE state. legacyFaithful: original only.
static void __cdecl
CutsceneLight_SetAmbientColours_hook(void)
{
	ClsVoidFn orig = s_clsOrigSetAmbientColours;
	if(!clsGateWanted()){
		if(orig) orig();
		glpGameplayPin("setamb");
		return;
	}
	if(orig) orig();
	CutsceneLight_Enforce("setamb");
}

// 0x735C70 detour: during a cutscene the original MUST NOT run - it clears
// rpLIGHTLIGHTATOMICS and turns the direct term off between entities (the
// flagW 35-71% span churn). The pin re-asserts the canonical flags instead.
// The scorched path (WorldReplaceNormalLightsWithScorched,
// app_light.cpp:230-236) shares this entry: scorched cutscene objects keep
// the direct term (small over-light, accepted per the plan risk table).
// legacyFaithful/gameplay: original only.
static void __cdecl
CutsceneLight_DeActivateDirectional_hook(void)
{
	ClsVoidFn orig = s_clsOrigDeActivateDirectional;
	if(!clsGateWanted()){
		if(orig) orig();
		return;
	}
	CutsceneLight_Enforce("deact");
}

// Build one trampoline stub: replay `proLen` verified prologue bytes (all
// three are position-independent except the E9 case handled below) and
// resume at resumeVa. Returns the stub or NULL.
static BYTE *
clsBuildStub(const BYTE *pro, size_t proLen, DWORD resumeVa, bool rebaseE9, DWORD e9Target)
{
	BYTE *t = s_clsTramp;
	if(!t)
		return NULL;
	s_clsTramp += 16;
	if(rebaseE9){
		t[0] = 0xE9;
		*(int *)(t + 1) = (int)(e9Target - (DWORD)(t + 5));
		FlushInstructionCache(GetCurrentProcess(), t, 5);
		return t;
	}
	memcpy(t, pro, proLen);
	t[proLen] = 0xE9;
	*(int *)(t + proLen + 1) = (int)(resumeVa - (DWORD)(t + proLen + 5));
	FlushInstructionCache(GetCurrentProcess(), t, (SIZE_T)proLen + 5);
	return t;
}

static bool
clsHookLive(DWORD site, DWORD hookVa)
{
	if(!SafeReadableSpan(site, 5))
		return false;
	if(*(const BYTE *)site != 0xE9)
		return false;
	const DWORD target = *(const DWORD *)(site + 1) + site + 5;
	return target == hookVa;
}

void
CutsceneLights_InstallHooks(void)
{
	static bool s_attempted = false;
	if(s_attempted)
		return;
	s_attempted = true;

	// One 96-byte executable block allocated HERE only (never per frame).
	BYTE *block = (BYTE *)VirtualAlloc(NULL, 96, MEM_COMMIT | MEM_RESERVE,
	                                   PAGE_EXECUTE_READWRITE);
	if(!block){
		dbglog("[CutsceneLight] writer=install tramp=alloc_fail hooks=0/3 - all detours SKIPPED (fail closed)");
		return;
	}
	memset(block, 0xCC, 96);
	s_clsTramp = block;

	int hooks = 0;

	// 0x735D90 SetLightColoursForPedsCarsAndObjects
	if(VerifySiteBytes(kVaSetLightColours, kProSetLightColours,
	                   sizeof(kProSetLightColours), "cutlight_setlcol")){
		BYTE *t = clsBuildStub(kProSetLightColours, sizeof(kProSetLightColours),
		                       kVaSetLightColours + sizeof(kProSetLightColours),
		                       false, 0);
		if(t){
			s_clsOrigSetLightColours = (ClsMultFn)t;
			InjectHook(kVaSetLightColours, CutsceneLight_SetLightColours_hook, PATCH_JUMP);
			if(clsHookLive(kVaSetLightColours, (DWORD)CutsceneLight_SetLightColours_hook))
				hooks++;
			else
				s_clsOrigSetLightColours = NULL;
		}
	}

	// 0x735D30 SetAmbientColours(void)
	if(VerifySiteBytes(kVaSetAmbientColours, kProSetAmbientColours,
	                   sizeof(kProSetAmbientColours), "cutlight_setamb")){
		BYTE *t = clsBuildStub(kProSetAmbientColours, sizeof(kProSetAmbientColours),
		                       kVaSetAmbientColours + sizeof(kProSetAmbientColours),
		                       false, 0);
		if(t){
			s_clsOrigSetAmbientColours = (ClsVoidFn)t;
			InjectHook(kVaSetAmbientColours, CutsceneLight_SetAmbientColours_hook, PATCH_JUMP);
			if(clsHookLive(kVaSetAmbientColours, (DWORD)CutsceneLight_SetAmbientColours_hook))
				hooks++;
			else
				s_clsOrigSetAmbientColours = NULL;
		}
	}

	// 0x735C70 DeActivateDirectional (prologue is itself a rel32 tail-jump)
	if(VerifySiteBytes(kVaDeActivateDirectional, kProDeActivateDirectional,
	                   sizeof(kProDeActivateDirectional), "cutlight_deact")){
		const int rel = *(const int *)(kProDeActivateDirectional + 1);
		const DWORD foldedTarget = kVaDeActivateDirectional + 5 + (DWORD)rel;
		BYTE *t = clsBuildStub(NULL, 0, 0, true, foldedTarget);
		if(t){
			s_clsOrigDeActivateDirectional = (ClsVoidFn)t;
			InjectHook(kVaDeActivateDirectional, CutsceneLight_DeActivateDirectional_hook, PATCH_JUMP);
			if(clsHookLive(kVaDeActivateDirectional, (DWORD)CutsceneLight_DeActivateDirectional_hook))
				hooks++;
			else
				s_clsOrigDeActivateDirectional = NULL;
		}
	}

	if(config && config->legacyFaithful != 0)
		dbglog("[CutsceneLight] writer=gate lf=1 hooks=%d/3 (legacyFaithful: all paths no-op)", hooks);
	else
		dbglog("[CutsceneLight] writer=install hooks=%d/3 (735D90 setlcol, 735D30 setamb, 735C70 deact; fail closed on drift)", hooks);
}
