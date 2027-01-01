// =============================================================================
// postfx_atmos.cpp - atmospheric post-effect passes (height fog, god rays),
// split out of postfx.cpp: HeightFogUnbindStages, DrawHeightFog, DrawGodRays.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved
// definition is byte-identical to the original apart from the linkage edits
// below. Linkage edits: `static` stripped from DrawHeightFog and DrawGodRays
// (declared in postfx_internal.h; called from ColourFilter_switch and
// registered in Initialise_skygfx in the residue). HeightFogUnbindStages stays
// file-static in this TU. The stale static forward declarations in postfx.cpp
// are dropped because postfx_internal.h declares both passes.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "atmos_system.h"	// ONE atmosphere system: Atmos_Resolve (single weather/altitude/timecycle resolver)

// DrawHeightFog is a full-screen post pass that samples ONLY the front buffer
// (s0) now - the fog field is depth-INDEPENDENT (analytic view-ray horizon /
// height fog), so no depth texture is ever bound and there is no INTZ-on-DS
// feedback window to suspend. Every exit path still drops stages 0..2 from
// the raw device AND RW's per-stage texture cache: a raw SetTexture bypasses
// the cache, so a later RwD3D9SetTexture(NULL) could no-op against a stale
// entry if only one layer were scrubbed.
static void
HeightFogUnbindStages(IDirect3DDevice9 *dev)
{
	if(!dev) return;
	for(DWORD stage = 0; stage < 3; stage++){
		dev->SetTexture(stage, NULL);
		RwD3D9SetTexture(NULL, stage);
	}
}

// NaN/Inf-safe finite fallback for shader constants (range compares are false
// on NaN, so NaN lands on the safe fallback instead of poisoning the pass).
static inline float
atmosFinite(float v, float def)
{
	if(!(v >= -1e30f)) return def;
	if(!(v <=  1e30f)) return def;
	return v;
}

// Replay PS c0-cN through the rw writer (keeps the cache coherent with the
// raw device after a pass replaced the bank directly).
static void
atmosRestorePSConsts(const float *saved, int count)
{
	if(!saved) return;
	for(int i = 0; i < count; i++)
		RwD3D9SetPixelShaderConstant(i, &saved[4 * i], 1);
}

// Bounded [HeightFog] depth-source receipt: one line per transition.
// The fog pass is depth-independent now (src=none always); the receipt is
// kept so a log grep can confirm the pass is NOT sampling prepass depth.
static int s_hfogDepthSrcLast = -1;
static void
HeightFogDepthReceipt(void)
{
	if(s_hfogDepthSrcLast == 0)
		return;
	s_hfogDepthSrcLast = 0;
	dbglog("[HeightFog] depth src=none (analytic ray/horizon distance fog; prepass depth not sampled; alias=%p)",
		(void*)g_ssaoDepthTex);
}

// -----------------------------------------------------------------------------
// Distance / height fog resolver — SINGLE SOURCE OF TRUTH (hybrid curve,
// 2027-01-01). All fog parameters are resolved here once per frame from
// (a) the timecycle colour set (farClip / fogStart / skyTop / skyBot),
// (b) the live weather blend (old/new type + interpolation + CWeather::Foggyness)
// and (c) the sky luminance (day/night).
//
// Distance term is a HYBRID: first half of [FogSt, FarClp] follows the
// VANILLA law (RenderWare rwFOGTYPELINEAR, Main.cpp:1897-1922), beyond the
// join+window it follows the original Koschmieder exponential
// (distance-fog.md), lerped in optical depth across a 12.5 % smoothstep
// window (C0+C1, no seam) — see docs/reports/fog-vanilla-match.md.
//
// The consumer is the full-screen post pass below, which runs on the FINAL
// composited frame (after colour filter / tonemap / IV grade / motion blur, before
// god rays). Every pipe (buildings, vehicles, peds, world, water, sky, clouds)
// is therefore fogged by the same field by construction: the PBR ps_3_0 draws
// never write oFog and the game's RW fog only reaches fixed-function draws, so
// this pass is the one place a uniform distance fog can exist.
// -----------------------------------------------------------------------------
static float
FogFinite(float v, float def)
{
	if(!(v >= -1e30f)) return def;
	if(!(v <=  1e30f)) return def;
	return v;
}

static float
FogClamp(float v, float lo, float hi)
{
	if(!(v >= lo)) return lo;	// NaN folds to lo
	if(v > hi) return hi;
	return v;
}

// Resolved fog field for one frame (see HeightFog.hlsl register map).
struct FogParams {
	float heightDensity;	// 1/m   exp height-fog extinction (c0.x)
	float H;				// m     height scale (c0.y)
	float startH;			// m     height-fog start height (c0.z)
	float maxFog;			// 0..1  opacity ceiling (c0.w)
	float skyCap;			// 0..1  sky/cloud-family ceiling (c3.w; 0.40 - keeps
							//       the native cloud layer visible, fog-cloud blend)
	float distStart;		// m     fog onset (c8.x) = vanilla FogSt (may be <0)
	float distBeta;			// 1/m   segment-B Koschmieder beta incl. wx (c8.y)
	float skyFalloff;		//       elevation fade (c8.z)
	float distEnd;			// m     horizon distance (c8.w) = vanilla FarClp
	float r, g, b;			// fog colour rgb (c1)
	// Vanilla LA smog (gta-reversed TimeCycle.cpp:308,317-343 CalcColoursForPoint):
	// weathers 2 EXTRASUNNY_SMOG_LA / 3 SUNNY_SMOG_LA blend their timecycle row
	// toward the clean twin (2->0, 3->1) by f = clamp((camZ-20)/200, 0, 1) —
	// full smog at/below 20 m, clean air at/above 220 m. smogAlt mirrors (1-f).
	float smogAlt;			// 0..1  vanilla altitude gate (1 <=20m, 0 >=220m)
	float smogAmt;			// 0..1  smog weather weight * smogAlt
	float camZ;				// m     camera world z (receipt only)
	// receipt-only diagnostics
	float visDist;			// m     segment-B visibility anchor (original law)
	float visOp;			// 0..1  opacity at visDist (original law)
	float opacityBase;		// 0..1  density-key anchor (0.80 at shipped 0.0018)
	float wxMult;			// combined density multiplier
	float wxFog, wxRain, wxSand, wxSmog, wxFoggy;
	float skyLuma, night;
	int   wxOld, wxNew;
	float wxInterp;
	int   fromConfig;
};

// =============================================================================
// ONE atmosphere system - single-source resolver (atmos_system.h).
//
// Every atmospheric consumer (fog pass, smog, IBL boost, colourcycle grade,
// A1 sky lift / A2 ambient cap, cloud coverage) reads THIS resolution instead
// of re-reading weather ids / the camera altitude on its own. Weather-type
// classes of GTA SA (eWeatherType ids 0..22, gta-reversed eWeatherType.h):
//   9 FOGGY_SF, 8/16 RAINY_SF/RAINY_COUNTRYSIDE, 19 SANDSTORM_DESERT,
//   2 EXTRASUNNY_SMOG_LA + 3 SUNNY_SMOG_LA = the ONLY vanilla smog weathers
//   (CalcColoursForPoint TimeCycle.cpp:317-343), 4 CLOUDY_LA (NOT smog).
// Weighted by the old->new interpolation. One classification table, one
// altitude gate, one smog amount, one receipt ([Atmos]).
// =============================================================================
bool Atmos_IsSmogWeather(int id){ return id == 2 || id == 3; }
bool Atmos_IsFogWeather(int id){ return id == 9; }
bool Atmos_IsRainWeather(int id){ return id == 8 || id == 16; }
bool Atmos_IsSandWeather(int id){ return id == 19; }
bool Atmos_IsCloudyWeather(int id){ return id == 4; }
int  Atmos_SmogCleanTwin(int id){ return (id == 2) ? 0 : ((id == 3) ? 1 : -1); }

static void
AtmosAddWeather(int id, float w, AtmosFrame &at)
{
	if(!(w > 0.0f)) return;
	if(Atmos_IsFogWeather(id)) at.wFog += w;
	else if(Atmos_IsRainWeather(id)) at.wRain += w;
	else if(Atmos_IsSandWeather(id)) at.wSand += w;
	else if(Atmos_IsSmogWeather(id)) at.wSmog += w;
	else if(Atmos_IsCloudyWeather(id)) at.wCloudy += w;
}

// Bounded [Atmos] correlation matrix receipt - the ONE line that ties every
// atmospheric input to every atmospheric effect this frame. Change-gated on
// quantized fields (timecycle interpolation jitters at sub-1% precision, so
// exact float compare would burn the budget) and hard-capped per session.
struct AtmosReceiptSnap {
	int valid;
	int wxOld, wxNew, wi;
	int wFog, wRain, wSand, wSmog, wCloudy, foggy, cloudCov;
	int camZ, altF, smogAlt, smogAmt;
	int fogMult, skyLuma, night, liftGate, refL;
	int tcTop[3], tcBot[3], tcFog, tcFar;
};
static AtmosReceiptSnap s_atmosLast;
static int s_atmosLines = 0;
static const int kAtmosReceiptMax = 96;

static int
AtmosQ(float v, float scale)
{
	float q = FogFinite(v, 0.0f) * scale;
	return (int)(q >= 0.0f ? q + 0.5f : q - 0.5f);
}

static void
AtmosReceipt(const AtmosFrame &at)
{
	AtmosReceiptSnap cur;
	memset(&cur, 0, sizeof(cur));
	cur.valid = 1;
	cur.wxOld = at.oldW; cur.wxNew = at.newW;
	cur.wi = AtmosQ(at.wInterp, 100.0f);
	cur.wFog = AtmosQ(at.wFog, 100.0f); cur.wRain = AtmosQ(at.wRain, 100.0f);
	cur.wSand = AtmosQ(at.wSand, 100.0f); cur.wSmog = AtmosQ(at.wSmog, 100.0f);
	cur.wCloudy = AtmosQ(at.wCloudy, 100.0f);
	cur.foggy = AtmosQ(at.foggy, 100.0f); cur.cloudCov = AtmosQ(at.cloudCoverage, 100.0f);
	cur.camZ = AtmosQ(at.camZ, 1.0f);
	cur.altF = AtmosQ(at.altF, 100.0f); cur.smogAlt = AtmosQ(at.smogAlt, 100.0f);
	cur.smogAmt = AtmosQ(at.smogAmt, 100.0f);
	cur.fogMult = AtmosQ(at.fogDensityMult, 100.0f);
	cur.skyLuma = AtmosQ(at.skyLuma, 100.0f); cur.night = AtmosQ(at.night, 100.0f);
	cur.liftGate = AtmosQ(at.skyLiftGate, 100.0f); cur.refL = AtmosQ(at.skyRefL, 100.0f);
	cur.tcTop[0] = at.tcSkyTop[0]; cur.tcTop[1] = at.tcSkyTop[1]; cur.tcTop[2] = at.tcSkyTop[2];
	cur.tcBot[0] = at.tcSkyBot[0]; cur.tcBot[1] = at.tcSkyBot[1]; cur.tcBot[2] = at.tcSkyBot[2];
	cur.tcFog = AtmosQ(at.tcFogStart, 1.0f); cur.tcFar = AtmosQ(at.tcFarClip, 1.0f);

	if(s_atmosLast.valid && memcmp(&s_atmosLast, &cur, sizeof(cur)) == 0)
		return;
	if(s_atmosLines >= kAtmosReceiptMax)
		return;
	if(!dbglog_throttle("atmos"))
		return;
	s_atmosLines++;
	s_atmosLast = cur;
	// Correlation matrix: inputs (wx/class/gate/camZ/tc) -> effects (smog,
	// fogMult, iblSmogBoost, ccCleanW, ambCapGate). Field names preserve the
	// former [Fog] / [Smog] grep tokens (wx=, w=(...), foggy=, skyLuma=, night=,
	// smogAlt=, smogAmt=, camZ=, pipes=, legacy=) plus the new cross-effect
	// columns, so existing log greps still match; one line, one receipt.
	dbglog("[Atmos] wx=%d->%d@%.2f class=(fog=%.2f rain=%.2f sand=%.2f smog=%.2f cloudy=%.2f) foggy=%.2f cloudCov=%.2f camZ=%.0fm alt=(f=%.2f smogAlt=%.2f) smog=(wx=%.2f amt=%.2f) sky=(luma=%.2f night=%.2f liftGate=%.2f refL=%.2f) tc=(skyTop=%d,%d,%d skyBot=%d,%d,%d fogStart=%.0f farClip=%.0f) fx=(fogMult=%.2f iblSmogBoost=%.2f ccCleanW=%.2f ambCapGate=%.2f) pipes=all(postfx:building+vehicle+ped+world+water+sky) consumers=fog,smog,ibl,colorcycle,sky,ambient,weather,clouds interior=0 legacy=0 n=%d/%d",
		at.oldW, at.newW, at.wInterp,
		at.wFog, at.wRain, at.wSand, at.wSmog, at.wCloudy,
		at.foggy, at.cloudCoverage, at.camZ,
		at.altF, at.smogAlt, at.wSmog, at.smogAmt,
		at.skyLuma, at.night, at.skyLiftGate, at.skyRefL,
		(int)at.tcSkyTop[0], (int)at.tcSkyTop[1], (int)at.tcSkyTop[2],
		(int)at.tcSkyBot[0], (int)at.tcSkyBot[1], (int)at.tcSkyBot[2],
		at.tcFogStart, at.tcFarClip,
		at.fogDensityMult, at.iblSmogBoost, at.ccSmogCleanW, at.skyLiftGate,
		s_atmosLines, kAtmosReceiptMax);
}

void
Atmos_Resolve(AtmosFrame &at)
{
	memset(&at, 0, sizeof(at));
	at.oldW = at.newW = -1;

	extern int16 &CWeather__OldWeatherType;
	extern int16 &CWeather__NewWeatherType;
	extern float &CWeather__InterpolationValue;
	extern float &CWeather__Foggyness;
	extern float &CWeather__CloudCoverage;
	const int o = (int)CWeather__OldWeatherType;
	const int n = (int)CWeather__NewWeatherType;
	at.oldW = (o >= 0 && o <= 22) ? o : -1;
	at.newW = (n >= 0 && n <= 22) ? n : -1;
	at.wxValid = (at.oldW >= 0 && at.newW >= 0);
	at.wInterp = FogClamp(FogFinite(CWeather__InterpolationValue, 0.0f), 0.0f, 1.0f);
	at.foggy = FogClamp(FogFinite(CWeather__Foggyness, 0.0f), 0.0f, 1.0f);
	at.cloudCoverage = FogClamp(FogFinite(CWeather__CloudCoverage, 0.0f), 0.0f, 1.0f);

	// Weather-class weights: old -> new blend over the ONE id table (ids out of
	// range contribute nothing, NaN interp folds to 0).
	at.wFog = at.wRain = at.wSand = at.wSmog = at.wCloudy = 0.0f;
	if(at.oldW >= 0) AtmosAddWeather(at.oldW, 1.0f - at.wInterp, at);
	if(at.newW >= 0) AtmosAddWeather(at.newW, at.wInterp, at);
	at.wFog = FogClamp(at.wFog, 0.0f, 1.0f); at.wRain = FogClamp(at.wRain, 0.0f, 1.0f);
	at.wSand = FogClamp(at.wSand, 0.0f, 1.0f); at.wSmog = FogClamp(at.wSmog, 0.0f, 1.0f);
	at.wCloudy = FogClamp(at.wCloudy, 0.0f, 1.0f);

	// Camera world Z for the vanilla smog altitude gate: the game's
	// CTimeCycle::CalcColoursForPoint blends the smog weather row toward the
	// clean row by f = clamp((camZ - 20) / 200, 0, 1) (gta-reversed
	// TimeCycle.cpp:308,317-343) - smog is an LA-basin ground layer.
	float camZ = 0.0f;
	{
		RwFrame *camF = Scene.camera ? RwCameraGetFrame(Scene.camera) : NULL;
		RwMatrix *camM = camF ? RwFrameGetLTM(camF) : NULL;
		if(camM) camZ = FogFinite(camM->pos.z, 0.0f);
	}
	at.camZ = FogClamp(camZ, -10000.0f, 10000.0f);
	{
		// camZ <= 20 m -> altF 0 (smog row, ground-level LA haze)
		// camZ >= 220 m -> altF 1 (clean row, above the smog layer)
		// NaN camera folds to 0 m = ground level, the same value the
		// timecycle smog blend uses for a missing camera.
		float f = (camZ - 20.0f) / 200.0f;
		if(!(f >= 0.0f)) f = 0.0f;
		if(f > 1.0f) f = 1.0f;
		at.altF = f;
		at.smogAlt = 1.0f - f;
		at.smogAmt = FogClamp(at.wSmog * at.smogAlt, 0.0f, 1.0f);
	}
	at.iblSmogBoost = at.smogAmt;	// IBL c8.w / DynamicSky: same smog amount
	at.ccSmogCleanW = at.altF;		// colourcycle: weight of the clean twin row
	at.ccSmogActive = Atmos_IsSmogWeather(at.oldW) || Atmos_IsSmogWeather(at.newW);

	// Sky luminance (the same "sky the player sees" signal pipeline_ambient and
	// water_upload use - ambient is pinned near 0 by the custom timecycle, so
	// it cannot separate day from night). Reads the engine's colour set.
	const CColourSet &tc = CTimeCycle__m_CurrentColours;
	{
		float topL = 0.2126f * FogFinite(tc.skyTopR / 255.0f, 0.4f)
		           + 0.7152f * FogFinite(tc.skyTopG / 255.0f, 0.5f)
		           + 0.0722f * FogFinite(tc.skyTopB / 255.0f, 0.6f);
		float botL = 0.2126f * FogFinite(tc.skyBotR / 255.0f, 0.5f)
		           + 0.7152f * FogFinite(tc.skyBotG / 255.0f, 0.5f)
		           + 0.0722f * FogFinite(tc.skyBotB / 255.0f, 0.5f);
		at.skyLuma = FogClamp(0.5f * (topL + botL), 0.0f, 1.0f);
		at.night = FogClamp((0.20f - at.skyLuma) / 0.20f, 0.0f, 1.0f);
	}
	at.tcSkyTop[0] = tc.skyTopR; at.tcSkyTop[1] = tc.skyTopG; at.tcSkyTop[2] = tc.skyTopB;
	at.tcSkyBot[0] = tc.skyBotR; at.tcSkyBot[1] = tc.skyBotG; at.tcSkyBot[2] = tc.skyBotB;
	at.tcFogStart = FogFinite(tc.fogStart, 0.0f);
	at.tcFarClip = FogFinite(tc.farClip, 0.0f);

	// Overcast A1 gate (weather.cpp): pre-lift sky luminance drives the A2
	// building ambient cap and the A4 CF tint. Correlation only - computed there.
	extern float g_bldSkyGate;
	extern float g_bldSkyRefL;
	at.skyLiftGate = FogClamp(FogFinite(g_bldSkyGate, 0.0f), 0.0f, 1.0f);
	at.skyRefL = FogClamp(FogFinite(g_bldSkyRefL, 0.0f), 0.0f, 1.0f);

	// Density multiplier: fog weather > sandstorm > LA smog (ground layer,
	// altitude-gated) > rain > ambient foggyness > night. The smog term
	// rides smogAmt, so climbing out of the basin fades it exactly like the
	// timecycle colours the engine already blends.
	at.fogDensityMult = 1.0f + 0.45f * at.wFog + 0.22f * at.wSand + 0.18f * at.wRain
	                  + 0.26f * at.smogAmt + 0.30f * at.foggy + 0.10f * at.night;
	if(!(at.fogDensityMult >= 1.0f)) at.fogDensityMult = 1.0f;
	if(at.fogDensityMult > 1.80f) at.fogDensityMult = 1.80f;

	AtmosReceipt(at);	// ONE [Atmos] correlation receipt (change-gated, capped)
}

// ==== Fix A: sky-ray elevation fade bounds (docs/reports/aces20-official-
// alignment.md §15.3 snippet A, user-signed-off 2027-01-01) ==================
// The sky/cloud family already carries the landed fog-cloud-blend split
// (skyCap = 0.40, HeightFog.hlsl family split), but the far-field veil still
// rode UP the sky with elevation: the sky-family opacity only fell off via
// exp(-z * skyFalloff), so mid sky kept ~0.12-0.29 of the warm-grey fog colour
// on top of the graded timecycle colour (the noon "flat dead grey" evidence,
// §15.2). Fix A fades the sky-family fog with the per-pixel view-ray
// elevation (smoothstep lo..hi of rayDir.z = sin(elevation)), so the sky
// above the horizon keeps its graded colour.
//   - BELOW the fade start (~8.6°) nothing moves: the horizon/cloud band
//     keeps the landed skyCap = 0.40 behaviour exactly (fog-cloud-blend.md
//     F2/F3 - do NOT fight it), and the geometry family is untouched (its
//     rays point down -> fade factor = 1 by construction).
//   - UPLOADED as c2.z/c2.w by the draw below: HeightFog.hlsl does not
//     depth-linearize, so its projInfo.z/w slots are free FOR THIS PASS ONLY
//     (all c0-c8 are saved and restored around the draw - no other pass ever
//     sees these values). Single source of truth for shader + receipt.
//   - MIRROR/GUARD CONTRACT: the shader falls back to these same 0.15/0.45
//     when the upload is stale/zero/non-finite (the skyCap guard pattern).
// Night anchor, weather/night colour shifts, legacyFaithful (postfx_lf early
// return in DrawHeightFog) and the receipt's legacy field order are all
// untouched by this block.
static const float kSkyElevFadeLo = 0.15f;	// fade start, sin(elev) ~ 8.6 deg
static const float kSkyElevFadeHi = 0.45f;	// fade end,   sin(elev) ~ 26.8 deg

// Bounded [PostFX] DrawHeightFog receipt: emitted on parameter change only,
// with a hard per-session line cap (steady config => one line). Values are
// quantized before the change test: the colour comes from the live timecycle
// interpolation and jitters every frame at sub-1% precision - the old exact
// float compare burned the whole 64-line budget in 3 seconds (live log
// 18:45:56-59: n=35..64/64).
struct HFogReceiptSnap {
	int valid;
	int density, H, startH, maxFog, distStart, distEnd, r, g, b, beta;
	const void *shader;
	int fromConfig;
};
static HFogReceiptSnap s_hfogLast;
static int s_hfogReceiptLines = 0;
static const int kHFogReceiptMax = 96;

static int
HFogQ(float v, float scale)
{
	float q = FogFinite(v, 0.0f) * scale;
	return (int)(q >= 0.0f ? q + 0.5f : q - 0.5f);
}

static void
HeightFogDrawReceipt(const FogParams &fp, float fogFracFar, int interior,
                     const void *shader)
{
	HFogReceiptSnap cur;
	memset(&cur, 0, sizeof(cur));
	cur.valid = 1;
	cur.density = HFogQ(fp.heightDensity, 100000.0f);
	cur.H = HFogQ(fp.H, 1.0f);
	cur.startH = HFogQ(fp.startH, 10.0f);
	cur.maxFog = HFogQ(fp.maxFog, 100.0f);
	cur.distStart = HFogQ(fp.distStart, 1.0f);
	cur.distEnd = HFogQ(fp.distEnd, 1.0f);
	cur.beta = HFogQ(fp.distBeta, 100000.0f);
	cur.r = HFogQ(fp.r, 100.0f); cur.g = HFogQ(fp.g, 100.0f); cur.b = HFogQ(fp.b, 100.0f);
	cur.shader = shader; cur.fromConfig = fp.fromConfig;
	const HFogReceiptSnap &p = s_hfogLast;
	if(p.valid
	   && p.density == cur.density && p.H == cur.H
	   && p.startH == cur.startH && p.maxFog == cur.maxFog
	   && p.distStart == cur.distStart && p.distEnd == cur.distEnd
	   && p.beta == cur.beta
	   && p.r == cur.r && p.g == cur.g && p.b == cur.b
	   && p.shader == cur.shader && p.fromConfig == cur.fromConfig)
		return;
	if(s_hfogReceiptLines >= kHFogReceiptMax)
		return;
	s_hfogReceiptLines++;
	s_hfogLast = cur;
	// Hybrid seam verification (throttled by the change gate above): join =
	// midpoint of [FogSt, FarClp]; fVan/fKosch are the two RAW segment values
	// AT the join - the window traverses exactly this gap, C0/C1 hold at the
	// window edges (see docs/reports/fog-vanilla-match.md continuity proof).
	float spanR = max(fp.distEnd - fp.distStart, 1.0f);
	float joinR = fp.distStart + 0.5f * spanR;
	float fVanR = 1.0f - expf(-fp.wxMult * 0.6931472f);			// seg A at join (tauV = ln2 x wx)
	float fKoschR = 1.0f - expf(-fp.distBeta * 0.5f * spanR);		// seg B at join
	// Legacy grep contract (field order preserved; new fields appended:
	// skyCap, then elevFade - fix A sky-ray elevation fade bounds).
	dbglog("[PostFX] DrawHeightFog: density=%.5f (key+tc*%.2f) H=%.0fm startH=%.1f maxFog=%.2f dist=%.0f..%.0fm fogFracFar=%.3f interior=%d colour=%s (%.2f,%.2f,%.2f) shader=%p depth=none n=%d/%d beta=%.5f vis=%.0fm seg=%.0fm fVan=%.3f fKosch=%.3f skyCap=%.2f elevFade=%.2f..%.2f",
		fp.heightDensity, 0.05f, fp.H, fp.startH, fp.maxFog,
		fp.distStart, fp.distEnd, fogFracFar, interior,
		fp.fromConfig ? "config" : "timecycle", fp.r, fp.g, fp.b, shader,
		s_hfogReceiptLines, kHFogReceiptMax, fp.distBeta, fp.visDist,
		joinR, fVanR, fKoschR, fp.skyCap,
		kSkyElevFadeLo, kSkyElevFadeHi);
	// The former [Fog] and [Smog] correlation lines are folded into the ONE
	// [Atmos] correlation receipt emitted by Atmos_Resolve() (same tokens:
	// wx=, w=(...), foggy=, skyLuma=, night=, smogAlt=, smogAmt=, camZ=,
	// pipes=, legacy=). This line stays the per-draw pass proof only.
}

void
DrawHeightFog(void)
{
	DBGLOG_ENTER("DrawHeightFog");
	if(postfx_lf() || !config || !config->heightFogEnable || !HeightFog)
		return;
	if(!CPostEffects::pRasterFrontBuffer)
		return;
	if(IsGameInMenuOrPaused()){
		// INTRO-FIX proof receipt (throttled): on subscene gap frames the RAW
		// CCutsceneMgr__ms_running is false but the sticky cutscene latch
		// holds the skip - this line proves the boundary frame did not draw
		// fog (it used to emit DrawHeightFog n=1/64 there).
		if(!CCutsceneMgr__ms_running && PostFxCutsceneActive() && dbglog_throttle("hfog_csgate"))
			dbglog("[PostFX] DrawHeightFog skip: cutscene-sticky (raw ms_running=0, latch hold)");
		return;
	}
	// Cutscene gate: cinematic cutscenes (a) are authored with their own
	// lighting/mood, (b) zero the timecycle so the analytic colour/range are
	// meaningless, and (c) include interiors where a view-ray horizon fog is
	// physically wrong. Live 02:14 log fired DrawHeightFog during the airport
	// intro cutscene and produced a gray veil frame next to the whiteout.
	// Same sticky cutscene gate the tonemap path uses
	// (PostFxCutsceneActive - holds through the subscene-boundary frames where
	// the raw CCutsceneMgr__ms_running flickers false). Defence in depth for
	// direct callers: the menu/pause gate above already includes the latch.
	if(PostFxCutsceneActive())
		return;

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	if(!Scene.camera)
		return;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas)
		return;
	int w = camRas->width;
	int h = camRas->height;
	if(w < 1 || h < 1)
		return;

	// Depth-independent by design (2026-12-25 23:27 mosaic fix): the fog
	// field is a smooth analytic function of the world view ray, camera
	// position and timecycle range. The quarter-res prepass depth only
	// covers PBR building silhouettes; mixing its valid pixels (small depth
	// fog) with invalid ones (analytic far fog) produced the 4px stair-step
	// blocky patches, and the old maxFog .35 / tauD .25 washed the frame
	// pale cyan. Do NOT re-introduce a depth sample here.
	HeightFogDepthReceipt();

	// Interiors are enclosed: distance/height fog must not wash small rooms.
	// The timecycle farClip/fogStart is outdoor-authored and can produce a
	// visible haze at interior distances. Skip cleanly (no state touched yet).
	const bool isInterior = (CGame__currArea && *CGame__currArea != 0);
	if(isInterior){
		if(dbglog_throttle("hfog_skip_interior"))
			dbglog("[HeightFog] SKIP interior=%d (enclosed room, distance/height fog disabled)", (int)isInterior);
		return;
	}

	// Underwater / tunnel / extra-colour interiors replace the colour set with
	// their own values (same gate weather.cpp:261 uses): the horizon fog would
	// fight the game's underwater blue or a tunnel's authored colour. Skip
	// cleanly (no state touched yet).
	{
		static float &CWeather__InTunnelness = *(float*)0xC81334;
		static float &CTimeCycle__m_ExtraColourInter = *(float*)0xB79E3C;
		float uw = FogFinite(CWeather__UnderWaterness, 0.0f);
		float tun = FogFinite(CWeather__InTunnelness, 0.0f);
		float extra = FogFinite(CTimeCycle__m_ExtraColourInter, 0.0f);
		if(uw > 0.0f || tun > 0.0f || extra > 0.0f){
			if(dbglog_throttle("hfog_skip_special"))
				dbglog("[Fog] SKIP special colour state uw=%.2f tunnel=%.2f extraColour=%.2f (distance fog off)",
					uw, tun, extra);
			return;
		}
	}

	// Re-sync the front buffer: ColourFilter_Modern leaves pRasterFrontBuffer
	// at the pre-tonemap graded intermediate. Without this the fog pass
	// repaints the camera from that stale buffer, which made enabling height
	// fog look like it was replacing the colour filter / tonemapper output.
	CPostEffects::UpdateFrontBuffer();

	// ---- Resolve the frame's atmosphere + fog field (ONE system) ---------
	// Atmos_Resolve (atmos_system.h) is the single resolver: timecycle
	// snapshot + weather classes + altitude gate + smog amount + sky luma +
	// fog density multiplier. The same call feeds IBL / colourcycle / sky /
	// ambient, so the field below and every other atmospheric effect derive
	// from one frame snapshot (and emit one [Atmos] correlation receipt).
	AtmosFrame at;
	Atmos_Resolve(at);
	FogParams fp;
	memset(&fp, 0, sizeof(fp));
	const float kFogDensityScale = 0.05f;	// INI density key -> m^-1 (unchanged)
	const float kFogMax = 0.94f;			// hybrid ceiling 94 % (spec; vanilla = 100 %)
	const float kSkyFogCap = 0.40f;		// sky/cloud-family ceiling (fog-cloud blend):
							// the native cloud layer draws fog-free in vanilla
							// (clouds force FOGENABLE=0), so the post fog must
							// never erase it; 0.40 keeps ~60 % cloud contrast
							// over the horizon haze. Geometry is NOT capped
							// here - the shader's far-edge ramp swallows it to
							// 1.0 at distEnd (vanilla reaches 100 % at FarClp).
	const float kSkyFalloff = 8.0f;			// sky elevation falloff exp(-z*8)

	// Height-fog term (Crytek exponential): unchanged mapping of the INI key,
	// with the heightFogHeightFalloff dimensionless key mapped to H metres.
	float fogDensityKey = FogFinite(config->heightFogDensity, 0.0018f);
	if(fogDensityKey <= 0.0f) fogDensityKey = 0.0018f;	// shipped default
	if(fogDensityKey > 0.004f) fogDensityKey = 0.004f;	// never a near-opaque wall
	float fogFalloff = FogFinite(config->heightFogHeightFalloff, 0.8f);
	if(!(fogFalloff > 0.0f)) fogFalloff = 0.1f;
	if(fogFalloff > 8.0f) fogFalloff = 8.0f;
	float fogHeightScale = FogClamp(100.0f / fogFalloff, 5.0f, 2000.0f);
	float tcScale = FogFinite(config->heightFogTimecycleScale, 1.0f);
	float tcDensity = 0.0f;
	if(tcScale > 0.0f && FogFinite(at.tcFogStart, 0.0f) > 1.0f){
		tcDensity = tcScale / FogFinite(at.tcFogStart, 1.0f);
		if(tcDensity > 0.001f) tcDensity = 0.001f;
	}
	float effectiveDensity = (fogDensityKey + tcDensity) * kFogDensityScale;
	if(!(effectiveDensity >= 0.0f)) effectiveDensity = 0.0f;
	fp.heightDensity = effectiveDensity;
	fp.H = fogHeightScale;
	fp.startH = FogFinite(config->heightFogStartHeight, 0.0f);
	fp.maxFog = kFogMax;
	fp.skyCap = kSkyFogCap;
	fp.skyFalloff = kSkyFalloff;

	// Distance range (metres): the VANILLA law - RenderWare runs linear fog
	// (rwFOGTYPELINEAR) between the camera fog distance = timecycle FogSt and
	// the far clip = FarClp (Main.cpp:1897-1922 sets both every frame; handy.cpp:129
	// sets FOGCOLOR = skyBot). Authored FarClp floor is 150 m (FOGGY/SANDSTORM
	// rows) - the old 400 m floor pushed those weathers' horizon 650 m past
	// vanilla. FogSt is used raw (vanilla values: 10 clear LA, 5 rain, 0 vegas
	// dawn, negative -22..-200 cloudy/foggy/sandstorm = fog from the camera);
	// only sanity clamps remain.
	float distEnd = FogFinite(at.tcFarClip, 0.0f);
	if(!(distEnd >= 150.0f)) distEnd = 800.0f;
	if(distEnd > 2500.0f) distEnd = 2500.0f;
	float distStart = FogFinite(at.tcFogStart, 0.0f);
	if(distStart > distEnd * 0.6f) distStart = distEnd * 0.6f;
	if(distStart < -500.0f) distStart = -500.0f;
	fp.distStart = distStart;
	fp.distEnd = distEnd;

	// All weather / altitude / sky / smog inputs below come from the ONE
	// AtmosFrame snapshot (Atmos_Resolve above) - the fog pass does not read
	// raw weather ids or the camera altitude on its own.
	fp.wxOld = at.oldW; fp.wxNew = at.newW; fp.wxInterp = at.wInterp;
	fp.wxFog = at.wFog; fp.wxRain = at.wRain; fp.wxSand = at.wSand;
	fp.wxSmog = at.wSmog; fp.wxFoggy = at.foggy;
	fp.camZ = at.camZ;
	fp.smogAlt = at.smogAlt; fp.smogAmt = at.smogAmt;
	fp.skyLuma = at.skyLuma; fp.night = at.night;
	fp.wxMult = at.fogDensityMult;

	// Distance curve: HYBRID (scope extension) - segment A (t <= join) is the
	// VANILLA LINEAR RAMP (RenderWare rwFOGTYPELINEAR FogSt->FarClp), so the
	// first half of the range is bit-faithful to vanilla; segment B (beyond
	// join+window) is the ORIGINAL Koschmieder exponential from
	// distance-fog.md, so the far field keeps its accuracy. The two raw
	// formulas differ at the join, so a one-sided 12.5 %-of-range smoothstep
	// window lerps their OPTICAL DEPTH across [join, join+window] - C0 AND C1
	// hold at both edges (smoothstep has zero slope there), no seam line.
	// Join = midpoint of [distStart, distEnd] (spec). Segment B keeps the
	// ORIGINAL anchor exactly:
	//   opacityAtVis = 0.62 + 0.20*(densityKey/0.002)  -> 0.80 at 0.0018
	//   visFrac      = clamp(0.75 - 0.20*tcScale, .30, .75) -> 0.65 at 0.5
	//   visDist      = distStart + visFrac*(distEnd - distStart)
	//   distBeta     = -ln(1 - opacityAtVis)/visDist * wxMult   (uploaded c8.y)
	// wxMult (weather/night/smog/rain/sand/foggy, 1..1.80) is applied ONCE:
	// it rides inside distBeta for segment B and scales tauV for segment A
	// (c3.z) - lerp is linear, so tau0 = wx*lerp(tauV0, tauK0, s), i.e. the
	// multiplier hits the COMBINED optical depth exactly once, never twice.
	// The density key enters only via opacityBase (segment B anchor) and the
	// height term - segment A stays vanilla-pure at wxMult 1.
	fp.opacityBase = FogClamp(0.62f + 0.20f * (fogDensityKey / 0.002f), 0.45f, 0.93f);
	float visFrac = FogClamp(0.75f - 0.20f * tcScale, 0.30f, 0.75f);
	float span = distEnd - distStart;
	if(!(span >= 1.0f)) span = 1.0f;
	fp.visDist = distStart + visFrac * span;
	// Guard: negative-FogSt rows (foggy -200 etc) can push the anchor <= 0;
	// fall back to the mid-range anchor so beta stays positive and finite.
	if(!(fp.visDist >= 1.0f)) fp.visDist = max(0.65f * span, 1.0f);
	fp.distBeta = FogClamp((-logf(1.0f - fp.opacityBase) / fp.visDist) * fp.wxMult, 0.0f, 0.05f);
	if(!(fp.distBeta >= 0.0f)) fp.distBeta = 0.0f;
	fp.visOp = FogClamp(1.0f - expf(-fp.distBeta * fp.visDist), 0.0f, 0.95f);

	// Colour: explicit config RGB wins (exact, no weather tint - the user asked
	// for that colour); else the VANILLA law: pure timecycle skyBot, nothing
	// else. gta-reversed TimeCycle.h:165-167 GetFogRed/Green/Blue() return
	// GetSkyBottomRed/Green/Blue() exactly, and RenderSkyPolys paints the
	// sky's horizon band from the same FOGCOLOR=skyBot (Main.cpp:1811-1878),
	// so fog colour == sky horizon colour BY CONSTRUCTION. That equality is
	// what lets the far-edge swallow (shader family split) meet the sky with
	// no step: the previous "muted aerial haze" recipe (skyTop mix 35 %,
	// desat 25 %, x0.85, rain/sand/smog grading) sat ~13 % luma below
	// vanilla's horizon (fog-vanilla-match.md §7.1) and drew a visible
	// colour step wherever fog coverage changed - the 14:17 draw-distance
	// line. Weather character still arrives through skyBot itself (the
	// timecycle row already blends smog/rain/sand sky colours).
	{
		float fogR = FogFinite(config->heightFogR, 0.0f);
		float fogG = FogFinite(config->heightFogG, 0.0f);
		float fogB = FogFinite(config->heightFogB, 0.0f);
		bool fogFromConfig = (fogR + fogG + fogB) > 0.001f;
		fp.fromConfig = fogFromConfig ? 1 : 0;
		if(!fogFromConfig){
			fogR = FogFinite(at.tcSkyBot[0] / 255.0f, 0.5f);
			fogG = FogFinite(at.tcSkyBot[1] / 255.0f, 0.5f);
			fogB = FogFinite(at.tcSkyBot[2] / 255.0f, 0.5f);
		}
		fp.r = FogClamp(fogR, 0.0f, 1.0f);
		fp.g = FogClamp(fogG, 0.0f, 1.0f);
		fp.b = FogClamp(fogB, 0.0f, 1.0f);
	}

	// Level-ray fog opacity at the horizon distance for the receipt - the
	// window ends at join+0.125*span = 0.625*span, so t = distEnd always lies
	// inside segment B: original Koschmieder tauD + height term, maxFog cap.
	float tauFar = fp.distBeta * max(0.0f, fp.distEnd - fp.distStart)
	             + fp.heightDensity * max(0.0f, fp.distEnd);
	float fogFracFar = 1.0f - expf(-tauFar);
	if(fogFracFar < 0.0f) fogFracFar = 0.0f;
	if(fogFracFar > kFogMax) fogFracFar = kFogMax;
	if(!(fogFracFar >= 0.0f) || !(fogFracFar <= 1.0f)) fogFracFar = 0.0f; // NaN/inf guard
	HeightFogDrawReceipt(fp, fogFracFar, (int)isInterior, HeightFog);
	// Correlation receipt: ONE [Atmos] line emitted by Atmos_Resolve() above
	// (supersedes the former separate [Fog] / [Smog] lines).

	// PS constants c0-c8 are shared by the whole postfx chain — save them so
	// the fog pass can't leak state into later same-frame/next-frame passes
	// (decouples height fog from tonemap/colourfilter consumers).
	float savedPSConsts[4 * 9];
	volatile bool savedPSConstsValid = false;

	// Declared before __try so the __except path can restore them too
	DWORD rawGeom[9];
	volatile bool rawGeomSaved = false;

	// ImmediateMode store flag: restored on the fault path.
	volatile bool imStored = false;
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatch below

	// Fullscreen quad (no depth binding, no depth hook window).
	__try {
		g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
		// Save raw geometry states BEFORE the Im2D state Set
		rawGeomSaved = SaveRawGeomStates(rawGeom);

		savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 9));

		CPostEffects::ImmediateModeRenderStatesStore();
		imStored = true;
		CPostEffects::ImmediateModeRenderStatesSet();
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		// s0: scene colour (front buffer). s1 is intentionally NOT bound: the
		// shader has no depth sampler.
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);

		// c0: fogParams — resolved height-fog values (fp).
		// x extinction (1/m), y height scale H in metres, z startHeight, w maxFog.
		float c0[4] = {
			fp.heightDensity,
			fp.H,
			fp.startH,
			fp.maxFog
		};
		RwD3D9SetPixelShaderConstant(0, c0, 1);

		// c1: fog colour (config RGB or calibrated timecycle horizon)
		float c1[4] = { fp.r, fp.g, fp.b, 1.0f };
		RwD3D9SetPixelShaderConstant(1, c1, 1);

		// c2: projInfo (same as SSAO pattern) — the xy pair (recipViewWindow,
		// finite-guarded) drives this pass's view-ray build.
		// FIX A: HeightFog never depth-linearizes, so its projInfo.z/w slots
		// are repurposed THIS PASS ONLY for the sky-ray elevation-fade bounds
		// (kSkyElevFadeLo/Hi above -> HeightFog.hlsl sky family). c0-c8 are
		// saved before the draw and restored after it, so no other pass ever
		// observes these two values (the former -nf/(f-n)/f/(f-n) pair was
		// uploaded here but never read by HeightFog.hlsl).
		RwCamera *cam = Scene.camera;
		float c2[4] = {
			atmosFinite(cam->recipViewWindow.x, 1.0f),
			atmosFinite(cam->recipViewWindow.y, 1.0f),
			kSkyElevFadeLo,
			kSkyElevFadeHi
		};
		RwD3D9SetPixelShaderConstant(2, c2, 1);

		// c3: front-buffer UV scale + the combined weather/night multiplier +
		// the sky/cloud-family fog ceiling (w, see kSkyFogCap).
		// s0 is the padded 2048² front buffer while the quad is camera-sized;
		// the shader fetches scene x fbParams.xy. fbParams.z = wxMult scales
		// segment A's optical depth (segment B carries wx inside c8.y) - the
		// lerp is linear, so wx lands on the COMBINED curve exactly once.
		float fbU = 1.0f, fbV = 1.0f;
		if(CPostEffects::pRasterFrontBuffer){
			fbU = (float)w / max((float)CPostEffects::pRasterFrontBuffer->width, 1.0f);
			fbV = (float)h / max((float)CPostEffects::pRasterFrontBuffer->height, 1.0f);
		}
		float c3[4] = { fbU, fbV, fp.wxMult, fp.skyCap };
		RwD3D9SetPixelShaderConstant(3, c3, 1);

		// c4: camera position
		RwFrame *camFrame = RwCameraGetFrame(cam);
		RwMatrix *camLTM = camFrame ? RwFrameGetLTM(camFrame) : NULL;
		float c4[4] = { 0, 0, 0, 0 };
		if(camLTM){
			c4[0] = atmosFinite(camLTM->pos.x, 0.0f);
			c4[1] = atmosFinite(camLTM->pos.y, 0.0f);
			c4[2] = atmosFinite(camLTM->pos.z, 0.0f);
		}
		RwD3D9SetPixelShaderConstant(4, c4, 1);

		// c5/c6/c7: camera basis vectors (world). c5 right, c6 up, c7 forward.
		// Full vectors so the shader can build the per-pixel world view ray.
		float c5[4] = { 0, 0, 0, 0 };
		float c6[4] = { 0, 0, 0, 0 };
		float c7[4] = { 0, 0, 1, 0 };
		if(camLTM){
			c5[0] = atmosFinite(camLTM->right.x, 1.0f);
			c5[1] = atmosFinite(camLTM->right.y, 0.0f);
			c5[2] = atmosFinite(camLTM->right.z, 0.0f);
			c6[0] = atmosFinite(camLTM->up.x, 0.0f);
			c6[1] = atmosFinite(camLTM->up.y, 1.0f);
			c6[2] = atmosFinite(camLTM->up.z, 0.0f);
			c7[0] = atmosFinite(camLTM->at.x, 0.0f);
			c7[1] = atmosFinite(camLTM->at.y, 0.0f);
			c7[2] = atmosFinite(camLTM->at.z, 1.0f);
		}
		RwD3D9SetPixelShaderConstant(5, c5, 1);
		RwD3D9SetPixelShaderConstant(6, c6, 1);
		RwD3D9SetPixelShaderConstant(7, c7, 1);

		// c8: distance fog (x onset m = FogSt, y segment-B Koschmieder beta
		// 1/m incl. wx, z sky elevation falloff, w horizon m = FarClp) — HeightFog.hlsl
		float c8[4] = { fp.distStart, fp.distBeta, fp.skyFalloff, fp.distEnd };
		RwD3D9SetPixelShaderConstant(8, c8, 1);

		// Render fullscreen quad — RT-sized with UV 0..1 (colorfilterVerts are a
		// hardcoded 2048² quad whose /2048 UVs misalign every screen-sized buffer)
		SetupFullscreenQuad((float)w, (float)h);
		// Defensive: a prior pass (e.g. half-res normal/bloom) can leak a
		// non-full viewport; HeightFog must cover the whole camera RT or a
		// timecycle-coloured fog band/line appears at the viewport boundary.
		{
			D3DVIEWPORT9 hfVP = { 0, 0, (DWORD)w, (DWORD)h, 0.0f, 1.0f };
			dev->SetViewport(&hfVP);
		}
		// Bump BEFORE the draw: if the draw faults, the pass's end-sync still
		// runs instead of leaving a stale front buffer behind.
		UFB_MarkCameraDirty(); // height fog renders into the camera raster
		overrideIm2dPixelShader = HeightFog;
		RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
		overrideIm2dPixelShader = nil;

		// Restore PS constants saved before the pass (fog c0-c8 overwrite) —
		// replayed through the rw writer so cached copies stay coherent.
		if(savedPSConstsValid){
			atmosRestorePSConsts(savedPSConsts, 9);
			savedPSConstsValid = false;
		}

		// Cleanup: drop s0 (front buffer) + any stale stages 0..2.
		HeightFogUnbindStages(dev);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);

		CPostEffects::ImmediateModeRenderStatesReStore();
		if(rawGeomSaved){
			RestoreRawGeomStates(rawGeom);
			rawGeomSaved = false;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault

		dbglog("[PostFX] DrawHeightFog CRASHED exception=0x%08X", GetExceptionCode());
		if(savedPSConstsValid){
			atmosRestorePSConsts(savedPSConsts, 9);
			savedPSConstsValid = false;
		}
		HeightFogUnbindStages(dev);
		if(imStored)
			CPostEffects::ImmediateModeRenderStatesReStore();
		if(rawGeomSaved)
			RestoreRawGeomStates(rawGeom);
	}
	g_inGuardedIm2DPass = outerGuard;

	// Sync front buffer so god rays can read the fogged scene
	CPostEffects::UpdateFrontBuffer();
}

// --- [GodRaysOut] bounded receipt -------------------------------------------
// Session-capped + per-tag throttled (same budget for draw and skip lines).
// Reports what was actually uploaded to the shader (c0-c2), the worst-case
// additive gain bound, the quad/FB UV domain and the live device blend state
// so a whiteout frame can be attributed or refuted without another run.
static const int kGodRaysOutMaxLines = 32;
static int s_godRaysOutLines = 0;

static bool
GodRaysOutDue(const char *tag)
{
	if(s_godRaysOutLines >= kGodRaysOutMaxLines)
		return false;
	if(!dbglog_throttle(tag ? tag : "godrays_out"))
		return false;
	s_godRaysOutLines++;
	return true;
}

static void
GodRaysOutSkip(const char *reason, float sx, float sy, int w, int h, int fbW, int fbH)
{
	if(!GodRaysOutDue("godrays_out_skip"))
		return;
	dbglog("[GodRaysOut] mode=skip reason=%s sun=(%.3f,%.3f) cam=%dx%d fb=%dx%d n=%d/%d",
		reason ? reason : "?", sx, sy, w, h, fbW, fbH,
		s_godRaysOutLines, kGodRaysOutMaxLines);
}

void
DrawGodRays(void)
{
	DBGLOG_ENTER("DrawGodRays");
	// legacyFaithful (F12): god rays are a MISSING (mod-only) effect; under
	// legacyFaithful nothing is drawn (byte-identical vanilla SA frame).
	if(postfx_lf())
		return;
	if(!config || !config->godRaysEnable || !GodRays)
		return;
	if(!CPostEffects::pRasterFrontBuffer)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive - holds through subscene-boundary gap frames where
	// the raw flag flickers false; gap frames used to attempt a draw with
	// per-shot sun projection = additive pop risk at every camera cut).
	if(IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	if(!Scene.camera)
		return;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas)
		return;
	int w = camRas->width;
	int h = camRas->height;
	if(w < 1 || h < 1)
		return;

	RwRaster *fbRas = CPostEffects::pRasterFrontBuffer;
	int fbW = fbRas ? fbRas->width : 0;
	int fbH = fbRas ? fbRas->height : 0;

	// ---- Hard guards: feedback / front-buffer validity --------------------
	// 1) s0 (front buffer) must not alias the camera raster we render into:
	//    sampling the bound render target is undefined (feedback lock).
	if(fbRas == camRas){
		GodRaysOutSkip("fb==camRas(feedback)", 0.0f, 0.0f, w, h, fbW, fbH);
		return;
	}
	// 2) The front buffer must hold the whole screen (padded >= screen): a
	//    smaller or zero-sized FB has no valid content rect to sample.
	if(fbW < w || fbH < h){
		GodRaysOutSkip("fb<screen", 0.0f, 0.0f, w, h, fbW, fbH);
		return;
	}
	// 3) The camera raster must be the trusted screen size. A transient
	//    sub-camera raster (envmap/reflection/IBL) would misplace the sun and
	//    the ray march.
	int scrW = 0, scrH = 0;
	if(GetScreenSize(&scrW, &scrH) && (w != scrW || h != scrH)){
		GodRaysOutSkip("camRas!=screen", 0.0f, 0.0f, w, h, fbW, fbH);
		return;
	}

	// ---- Sun projection (shared helper) -----------------------------------
	// FxGetSunScreenPos carries the corrected row-vector perspective divide
	// (w_clip = vz * proj.m[2][3], NOT m[3][2] which was B32 = -fn/(f-n) ~
	// -0.1), finite sun-dir checks, behind-camera/ortho reject and the
	// [-0.5,1.5] offscreen gate. The old inline copy used m[3][2], which
	// mirrored and ~10x-scaled the sun UV and let behind-camera suns pass.
	float sunScreenX = 0.5f, sunScreenY = 0.5f;
	if(!FxGetSunScreenPos(&sunScreenX, &sunScreenY))
		return;
	// sunVis contract replicated from GodRays.hlsl (1 inside the viewport,
	// fading over the 0.5-UV margin). NaN-safe.
	float ex = fabsf(sunScreenX - 0.5f) - 0.5f;
	float ey = fabsf(sunScreenY - 0.5f) - 0.5f;
	float sunFade = max(ex, ey) * 2.0f;
	if(!(sunFade > 0.0f)) sunFade = 0.0f;
	if(sunFade > 1.0f) sunFade = 1.0f;
	float sunVis = 1.0f - sunFade;
	if(!(sunVis > 0.01f))
		return;
	// Soft margin: the shader fades sunVis to 0 over a 0.5-UV margin and
	// clamps/edge-fades samples, so near-edge suns must NOT be hard-skipped
	// (that caused a frame-to-frame bronze/blue sky flash when the projected
	// sun sat on the screen edge, e.g. y~=0 toggling in/out of [0,1]).
	// Keep a generous reject only for suns far outside the sampled domain.
	{
		const float kSunMargin = 0.45f;
		if(!(sunScreenX >= -kSunMargin && sunScreenX <= 1.0f + kSunMargin &&
		     sunScreenY >= -kSunMargin && sunScreenY <= 1.0f + kSunMargin)){
			GodRaysOutSkip("sun offscreen(margin)", sunScreenX, sunScreenY, w, h, fbW, fbH);
			return;
		}
	}

	// ---- Parameter sanitize + hard additive-gain bound --------------------
	// Worst-case per-channel add: exposure * weight * sum(decay^i) * sunVis
	// (edge/masks/scene <= 1; camera raster is 8-bit so scene <= 1). The
	// shipped defaults bound out at 20 * 0.0034 = 0.068. Config/INI values are
	// otherwise unbounded (menu allows exposure 0.05 -> >1.0 = whiteout), so
	// clamp the inputs AND scale exposure down if the bound still exceeds
	// kGrGainMax. density > 1 would overshoot past the sun and leave content;
	// the shader itself clamps numSamples to 20.
	static const float kGrExposureDef = 0.0034f;
	static const float kGrExposureMax = 0.02f;
	static const float kGrDecayDef    = 1.0f;
	static const float kGrDensityDef  = 0.84f;
	static const float kGrDensityMax  = 1.0f;
	static const float kGrWeightDef   = 1.0f;
	static const float kGrWeightMax   = 2.0f;
	static const float kGrGainMax     = 0.25f;

	float grExposure = config->godRaysExposure;
	if(!(grExposure > 0.0f)) grExposure = kGrExposureDef;	// <=0 or NaN
	if(grExposure > kGrExposureMax) grExposure = kGrExposureMax;
	float grDecay = config->godRaysDecay;
	if(!(grDecay > 0.0f && grDecay <= 1.0f)) grDecay = kGrDecayDef;
	float grDensity = config->godRaysDensity;
	if(!(grDensity > 0.0f)) grDensity = kGrDensityDef;
	if(grDensity > kGrDensityMax) grDensity = kGrDensityMax;
	float grWeight = config->godRaysWeight;
	if(!(grWeight > 0.0f)) grWeight = kGrWeightDef;
	if(grWeight > kGrWeightMax) grWeight = kGrWeightMax;

	int taps = config->godRaysNumSamples;
	if(taps < 1) taps = 20;
	int tapCap = max(8, h / 30);
	if(taps > tapCap) taps = tapCap;
	if(taps > 20) taps = 20;	// GodRays.hlsl clamps numSamples to 20

	float decaySum = 0.0f, wPow = 1.0f;
	for(int i = 0; i < taps; i++){
		decaySum += wPow;
		wPow *= grDecay;
	}
	float gainBound = grExposure * grWeight * decaySum * sunVis;
	if(!(gainBound > 0.0f) || !(gainBound == gainBound)){
		GodRaysOutSkip("gain invalid", sunScreenX, sunScreenY, w, h, fbW, fbH);
		return;
	}
	bool gainClamped = false;
	if(gainBound > kGrGainMax){
		float k = kGrGainMax / gainBound;
		grExposure *= k;
		gainBound = kGrGainMax;
		gainClamped = true;
	}

	// Re-sync the front buffer so god rays read the current post-grade frame
	// (pRasterFrontBuffer may still hold the pre-tonemap intermediate if the
	// earlier effects were disabled this frame). Below every gate: the pass
	// never samples it on an early-out path.
	CPostEffects::UpdateFrontBuffer();

	// ---- Target RT hard guard: RT0 must be camera-sized -------------------
	// The pass relies on the current RT being the camera raster; verify the
	// live RT0 dimensions before drawing (a foreign/stale target would get
	// the rays composited into it while we still mark the camera dirty).
	int rtW = 0, rtH = 0;
	bool rtOk = false;
	{
		IDirect3DSurface9 *rt0 = NULL;
		if(SUCCEEDED(dev->GetRenderTarget(0, &rt0)) && rt0){
			D3DSURFACE_DESC rd;
			if(SUCCEEDED(rt0->GetDesc(&rd))){
				rtW = (int)rd.Width;
				rtH = (int)rd.Height;
				rtOk = (rtW == w && rtH == h);
			}
			rt0->Release();
		}
	}
	if(!rtOk){
		GodRaysOutSkip("rt0 mismatch", sunScreenX, sunScreenY, w, h, fbW, fbH);
		return;
	}

	// ---- Quad + c0 UV domain ----------------------------------------------
	// RT-sized quad whose UVs span the valid padded-FB content rect
	// (w/fbW, h/fbH): texel-exact 1:1 sampling of pRasterFrontBuffer for any
	// FB size (colorfilterVerts are a hardcoded 2048^2 quad). c0 is uploaded
	// in that same texcoord domain (sunScreen -> sunUV): with density <= 1
	// every marched sample is a convex combination of the pixel texcoord and
	// sunUV, so it stays inside the valid content rect (never the pad).
	float uMax = (float)w / (float)fbW;
	float vMax = (float)h / (float)fbH;
	if(uMax > 1.0f) uMax = 1.0f;
	if(vMax > 1.0f) vMax = 1.0f;
	float c0x = sunScreenX * uMax;
	float c0y = sunScreenY * vMax;

	RwIm2DVertex grQuad[4];
	{
		static const float qpx[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
		static const float qpy[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
		static const float quu[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
		static const float qvv[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
		for(int i = 0; i < 4; i++){
			RwIm2DVertex *v = &grQuad[i];
			v->x = qpx[i] * (float)w;
			v->y = qpy[i] * (float)h;
			v->z = 0.0f;
			v->rhw = 1.0f;
			v->u = quu[i] * uMax;
			v->v = qvv[i] * vMax;
			RwIm2DVertexSetIntRGBA(v, 255, 255, 255, 255);
		}
	}
	static RwImVertexIndex grIdx[6] = { 0, 1, 2, 0, 2, 3 };

	// SEH-fenced state/setup/draw phase: a fault must still leave the
	// ImmediateMode snapshot, raw geom states and PS constants restored.
	DWORD rawGeom[9];
	bool rawGeomSaved = false;
	float savedPSConsts[4 * 8];
	volatile bool savedPSConstsValid = false;
	volatile bool imStored = false;
	LONG outerGuard = g_inGuardedIm2DPass;

	__try {
		g_inGuardedIm2DPass = 1;
		rawGeomSaved = SaveRawGeomStates(rawGeom); // no depth hook in this pass

		CPostEffects::ImmediateModeRenderStatesStore();
		imStored = true;
		CPostEffects::ImmediateModeRenderStatesSet();
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		// Enable additive blending — through the RW cache FIRST, then the
		// L1+L2+L3 chokepoint (rw cache + RW driver pending + raw device) so
		// RwIm2D re-emitting its cached rwRENDERSTATEVERTEXALPHAENABLE at draw
		// time cannot rewrite D3DRS_ALPHABLENDENABLE=FALSE over the raw set.
		// The draw would then degrade to a REPLACE of the whole screen with the
		// shader's ray-only output (GodRays.hlsl deliberately emits NO scene
		// colour for the additive contract).
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
		pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, TRUE);
		pipeDeviceStateSet(D3DRS_SRCBLEND, D3DBLEND_ONE);
		pipeDeviceStateSet(D3DRS_DESTBLEND, D3DBLEND_ONE);

		// s0: scene color (front buffer)
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);

		// Save PS c0-c7 (this pass overwrites c0-c2) so later same-frame/week
		// passes do not inherit the ray constants.
		savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 8));

		// c0: sun position in the quad's texcoord domain (see above). Clamp to the
	// allowed margin so a near-edge sun never targets an extreme UV.
	{
		float c0xC = c0x; float c0yC = c0y;
		float uLo = -0.45f * uMax, uHi = (1.0f + 0.45f) * uMax;
		float vLo = -0.45f * vMax, vHi = (1.0f + 0.45f) * vMax;
		if(c0xC < uLo) c0xC = uLo; if(c0xC > uHi) c0xC = uHi;
		if(c0yC < vLo) c0yC = vLo; if(c0yC > vHi) c0yC = vHi;
		c0x = c0xC; c0y = c0yC;
	}
		float c0[4] = { c0x, c0y, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(0, c0, 1);

		// c1: ray params — sanitized + hard-bounded above
		float c1[4] = { grExposure, grDecay, grDensity, grWeight };
		RwD3D9SetPixelShaderConstant(1, c1, 1);

		// c2: num samples (hard-capped to the shader's 20-tap loop)
		float c2[4] = { (float)taps, 0.0f, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(2, c2, 1);

		// ---- Blend hard guard + bounded receipt --------------------------------
		// Read the live device blend block back: if the additive pair is not
		// actually live on the device, skip the draw (a REPLACE with ray-only
		// output is worse than no rays) and report the mismatch.
		DWORD devBlend = 0, devSrc = 0, devDst = 0;
		bool devReadOk = SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend)) &&
		                 SUCCEEDED(dev->GetRenderState(D3DRS_SRCBLEND, &devSrc)) &&
		                 SUCCEEDED(dev->GetRenderState(D3DRS_DESTBLEND, &devDst));
		bool blendOk = devReadOk && devBlend == TRUE &&
		               devSrc == (DWORD)D3DBLEND_ONE && devDst == (DWORD)D3DBLEND_ONE;

		if(!blendOk){
			if(GodRaysOutDue("godrays_out_skip"))
				dbglog("[GodRaysOut] mode=skip reason=blend_mismatch sun=(%.3f,%.3f) dev(blend=%lu src=%lu dst=%lu) want(blend=1 src=%d dst=%d) n=%d/%d",
					sunScreenX, sunScreenY,
					(unsigned long)devBlend, (unsigned long)devSrc, (unsigned long)devDst,
					(int)D3DBLEND_ONE, (int)D3DBLEND_ONE,
					s_godRaysOutLines, kGodRaysOutMaxLines);
		}else{
			// Pass breadcrumb (legacy grep contract) + bounded [GodRaysOut].
			if(dbglog_throttle("grad_draw"))
				dbglog("[PostFX] DrawGodRays: sun=(%.2f,%.2f) c0=(%.3f,%.3f) exp=%.4f dec=%.2f shader=%p blend=ONE/ONE(rw+raw)",
					sunScreenX, sunScreenY, c0x, c0y, grExposure, grDecay, GodRays);
			if(GodRaysOutDue("godrays_out")){
				RwUInt32 rwBlend = 0, rwSrc = 0, rwDst = 0;
				RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwBlend);
				RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
				RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
				dbglog("[GodRaysOut] mode=draw reason=%s sun=(%.3f,%.3f) c0=(%.3f,%.3f) vis=%.2f c1=(%.4f,%.2f,%.2f,%.2f) c2=(%d) gain=%.3f fb=%dx%d uv=(%.4f,%.4f) rt=%dx%d dev(blend=%lu src=%lu dst=%lu) rw(blend=%lu src=%lu dst=%lu) n=%d/%d",
					gainClamped ? "gain_clamped" : "ok",
					sunScreenX, sunScreenY, c0x, c0y, sunVis,
					grExposure, grDecay, grDensity, grWeight, taps, gainBound,
					fbW, fbH, uMax, vMax, rtW, rtH,
					(unsigned long)devBlend, (unsigned long)devSrc, (unsigned long)devDst,
					(unsigned long)rwBlend, (unsigned long)rwSrc, (unsigned long)rwDst,
					s_godRaysOutLines, kGodRaysOutMaxLines);
			}

			// Render fullscreen quad — SEH-guarded so the override clears on fault too.
			guardedIm2DRender(GodRays, rwPRIMTYPETRILIST, grQuad, 4, grIdx, 6, "godrays");
			UFB_MarkCameraDirty(); // god rays rendered into the camera raster
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;
		if(dbglog_throttle("godrays_crash"))
			dbglog("[PostFX] DrawGodRays CRASHED exception=0x%08X", GetExceptionCode());
	}
	g_inGuardedIm2DPass = outerGuard;

	// Restore PS constants saved before the pass (c0-c2 overwritten) through
	// the rw writer so cached copies stay coherent with the device.
	if(savedPSConstsValid)
		atmosRestorePSConsts(savedPSConsts, 8);

	if(imStored){
		// Cleanup — blend OFF through the rw cache FIRST (guaranteed transition),
		// then the 3-layer chokepoint for the raw mirror; blend factors back
		// through the rw cache too. NO explicit TRUE re-sets here: the old
		// sequence (pipeDeviceStateSet(ALPHABLENDENABLE,FALSE) followed by
		// RwRenderStateSet(VERTEXALPHAENABLE,TRUE)) left the rw cache at blend-on
		// while L2/L3 held blend-off until the raw restore repaired it (state
		// drift). ReStore + RestoreRawGeomStates restore the pre-pass snapshot
		// through all three layers, with the canonical on-states last.
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
		pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);

		CPostEffects::ImmediateModeRenderStatesReStore();
	}
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}
}
