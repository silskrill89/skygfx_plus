// weather_sun.cpp - sun colour/scalar scaling and ApplySunConfig
// (split from weather.cpp)

#include "skygfx.h"
#include "weather.h"
#include "weather_internal.h"

// ============================================================
// Apply sun config multipliers to m_CurrentColours.
// Called every frame from RenderScene_hook, after CTimeCycle::Update()
// but before any rendering reads the values.
// Runs unconditionally — no weather blend checks (the exp-19 alt-timecyc
// path was removed; see docs/reports/atmosphere-unification.md).
// This is the SINGLE owner of the sun intensity knobs: Weather_Update must
// not scale them as well or the effect is applied twice per frame.
// ============================================================

// Idempotent scaling state. CTimeCycle::Update rewrites m_CurrentColours every
// frame during play, but NOT while the game is paused, so a naive in-place
// multiply compounds to saturation. Per field we remember the raw base we last
// saw and the value we wrote: if the live value still equals what we wrote, the
// game did not regenerate it and we reuse the saved base instead of multiplying
// an already-multiplied value again.
struct SunColorScale {
	short baseR, baseG, baseB;   // raw values before scaling
	short outR,  outG,  outB;    // values we wrote last frame
	bool  valid;
};
struct SunFloatScale {
	float base, out;
	bool  valid;
};
static SunColorScale g_sunCoronaScale = { 0,0,0, 0,0,0, false };
static SunColorScale g_sunCoreScale   = { 0,0,0, 0,0,0, false };
static SunFloatScale g_spriteBrightScale = { 0.0f, 0.0f, false };
static SunFloatScale g_spriteSizeScale   = { 0.0f, 0.0f, false };

// Config knobs are 0.0-2.0. Keep up to 4x headroom (the [0,4] bound) but never
// allow negative, NaN or unbounded values to invert/saturate the sun. A 0 factor
// is legal (turn the effect off) and stays idempotent thanks to the base cache.
static float ClampSunFactor(float f){
	if(!(f >= 0.0f)) return 0.0f;
	if(f > 4.0f) return 4.0f;
	return f;
}
// Clamp a scaled channel to the valid byte range, folding NaN to 0.
static short ClampSunByte(float v){
	if(!(v >= 0.0f)) return 0;
	if(v > 255.0f) return 255;
	return (short)v;
}

static void ApplySunColorScale(short &r, short &g, short &b, float factor, SunColorScale &st){
	factor = ClampSunFactor(factor);
	if(st.valid && r == st.outR && g == st.outG && b == st.outB){
		// Not regenerated since last frame -> restore the saved base.
		r = st.baseR; g = st.baseG; b = st.baseB;
	}
	st.baseR = r; st.baseG = g; st.baseB = b;
	r = ClampSunByte((float)st.baseR * factor);
	g = ClampSunByte((float)st.baseG * factor);
	b = ClampSunByte((float)st.baseB * factor);
	st.outR = r; st.outG = g; st.outB = b;
	st.valid = true;
}

static void ApplySunFloatScale(float &v, float factor, SunFloatScale &st){
	factor = ClampSunFactor(factor);
	if(st.valid && v == st.out) v = st.base;
	st.base = v;
	float out = st.base * factor;
	if(!(out >= 0.0f)) out = 0.0f; else if(out > 255.0f) out = 255.0f;
	v = out;
	st.out = v;
	st.valid = true;
}

void Weather_ApplySunConfig(void){
	if(!config) return;
	extern CColourSet &CTimeCycle__m_CurrentColours;
	CColourSet &tc = CTimeCycle__m_CurrentColours;

	// Always run (even at factor 1.0) so the base can be restored after a
	// runtime config change and so paused frames never compound.
	// Scale sun corona/core color (PS2→PC conversion fix).
	ApplySunColorScale(tc.sunCoronaR, tc.sunCoronaG, tc.sunCoronaB, config->sunCoronaIntensity, g_sunCoronaScale);
	ApplySunColorScale(tc.sunCoreR, tc.sunCoreG, tc.sunCoreB, config->sunCoreIntensity, g_sunCoreScale);
	// Scale lens flare streak intensity and size.
	ApplySunFloatScale(tc.spriteBrightness, config->sunStreakIntensity, g_spriteBrightScale);
	ApplySunFloatScale(tc.spriteSize, config->sunStreakSize, g_spriteSizeScale);
}
// Rockstar's sun colour: CTimeCycle::SetLightsWithTimeOfDayColour hands the
// directional light one grey scalar for R, G and B alike,
//   m_fIllumination * 255/256 * CCoronas::LightsMult
// instead of the timecyc Dir column. Kept in the Dir column's 0..1 units so
// Weather__Dir* stays the one carrier of the sun light colour.
static float Weather_RockstarSunScalar(void){
	extern CColourSet &CTimeCycle__m_CurrentColours;
	extern float &CCoronas__LightsMult;
	float illum = CTimeCycle__m_CurrentColours.illumination;
	// `!(v >= 0)` also folds NaN, the convention used throughout this file.
	if(!(illum >= 0.0f)) illum = 0.0f;
	float mult = CCoronas__LightsMult;
	// GetLightsMult() treats a non-positive LightsMult as 1; do the same so a
	// zeroed global can never black out the sun.
	if(!(mult > 0.0f)) mult = 1.0f;
	float v = illum * (255.0f / 256.0f) * mult;
	// Weather__Dir* is documented 0..1 (gta.h). The !(v >= 0) form folds NaN
	// (e.g. 0 * +Inf) as well, so the 0..1 invariant cannot be bypassed.
	if(!(v >= 0.0f)) v = 0.0f;
	else if(v > 1.0f) v = 1.0f;
	return v;
}

// Write the Rockstar scalar into all three Weather__Dir* channels. Returns true
// when the value changed since the previous call (same gating the Dir path uses).
bool Weather_ApplyRockstarSunScalar(void){
	extern CColourSet &CTimeCycle__m_CurrentColours;
	extern float &CCoronas__LightsMult;
	float v = Weather_RockstarSunScalar();
	bool changed = !g_dirAppliedOnce
		|| v != Weather__DirRed
		|| v != Weather__DirGreen
		|| v != Weather__DirBlue;
	Weather__DirRed = Weather__DirGreen = Weather__DirBlue = v;
	static bool s_logged = false;
	if(!s_logged){
		s_logged = true;
		dbglog("[wx_dir] sun source=illumination illum=%.3f lightsMult=%.3f -> %.3f",
		       CTimeCycle__m_CurrentColours.illumination, CCoronas__LightsMult, v);
	}
	return changed;
}
