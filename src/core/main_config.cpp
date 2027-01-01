// main_config.cpp - role "config", split out of main.cpp.
// Function bodies unchanged; only file placement and, where a symbol
// crosses a TU, its linkage changed. Shared declarations:
// main_internal.h.
#include "main_internal.h"
#include "sunShadow.h"	// sun shadow map M1 enable flag (default off)

// presets.cpp: name of the first preset-owned field that has diverged from
// config->preset (NULL when the config matches the preset or is CUSTOM).
extern const char *PresetDivergentField(const Config *c);

// ---- Shared range helpers (dedupe) ----------------------------------------
// Every load/reload/save clamp below used to repeat the two-line
// `if(v < lo) v = lo; if(v > hi) v = hi;` pair (94 sites). clampInt/clampFloat
// keep the exact comparison semantics: NaN fails both comparisons and is
// returned unchanged (same as the old code; readfloat rejects NaN at parse).
static inline int
clampInt(int v, int lo, int hi)
{
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

static inline float
clampFloat(float v, float lo, float hi)
{
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

// Finite check without relying on <cmath>: NaN fails v == v, +-inf exceeds
// the largest finite float. Single gate for readfloat() reject and the IV
// grade clamp (previously duplicated as ivFinite + an inline test).
static inline bool
isFiniteFloat(float v)
{
	return v == v && v <= 3.402823466e+38F && v >= -3.402823466e+38F;
}

// Q28 / Q24 / Q30 / Q43 legacy levers: 0/1 toggles, clamped identically at
// INI load, refreshIni (reload/setConfig) and saveConfigTo. Single helper so
// the three call sites cannot drift.
static void
clampLegacyLevers(Config *c)
{
	if(!c)
		return;
	c->treeAlphaMipBoost = clampInt(c->treeAlphaMipBoost, 0, 1);
	c->bldSplatTerrainOnly = clampInt(c->bldSplatTerrainOnly, 0, 1);
	c->bldTacOpaqueAlphaGuard = clampInt(c->bldTacOpaqueAlphaGuard, 0, 1);
	c->ededWindEnable = clampInt(c->ededWindEnable, 0, 1);
}

// [SkyGfx] textureDetile / textureDetileStrength (pattern breakup on tileable
// repeats): 0/1 gate + 0..1 strength, clamped identically at INI load,
// refreshIni (reload/setConfig) and saveConfigTo. readfloat already rejects
// NaN at parse, so the strength only ever needs the range clamp.
static void
clampDetileConfig(Config *c)
{
	if(!c)
		return;
	c->textureDetile = clampInt(c->textureDetile, 0, 1);
	c->textureDetileStrength = clampFloat(c->textureDetileStrength, 0.0f, 1.0f);
}

// [SkyGfx] detailMapIntensity (detail-map modulation multiplier): 0..3,
// default 1.15, clamped identically at INI load, refreshIni (reload/setConfig)
// and saveConfigTo. readfloat already rejects NaN at parse; SkyDetailMapIntensity
// repeats the clamp as defence in depth.
static void
clampDetailMapIntensity(Config *c)
{
	if(!c)
		return;
	c->detailMapIntensity = clampFloat(c->detailMapIntensity, 0.0f, 3.0f);
}

// [SkyGfx] anisoLevel (anisotropic filtering level): 0..16, default 16,
// clamped identically at INI load, refreshIni (reload/setConfig) and
// saveConfigTo. SkyAnisoLevel (skygfx.h) repeats the clamp as defence in
// depth and additionally forces 0 under legacyFaithful; the device hook
// clamps to D3DCAPS9::MaxAnisotropy at arm.
static void
clampAnisoLevel(Config *c)
{
	if(!c)
		return;
	c->anisoLevel = clampInt(c->anisoLevel, 0, 16);
}

char*
getpath(char *path)
{
	static char tmppath[MAX_PATH];
	FILE *f;

	if(!path)
		return NULL;
	f = fopen(path, "r");
	if(f){
		fclose(f);
		return path;
	}
	extern char asipath[];
	// Explicit NUL first: asipath is a MAX_PATH buffer filled with strncpy by
	// readIni and may have been full-length, so an unbounded strncpy here could
	// leave tmppath unterminated and underflow the old strncat size argument.
	tmppath[0] = '\0';
	strncat(tmppath, asipath, sizeof(tmppath) - 1);
	size_t cur = strlen(tmppath);
	if(cur < sizeof(tmppath) - 1)
		strncat(tmppath, path, sizeof(tmppath) - cur - 1);
	f = fopen(tmppath, "r");
	if(f){
		fclose(f);
		return tmppath;
	}
	return NULL;
}

void
resetValues(void)
{
	if(!config)
		return;
	CPostEffects::m_bRadiosity = config->doRadiosity;
	CPostEffects::m_RadiosityFilterPasses = config->radiosityFilterPasses;
	CPostEffects::m_RadiosityRenderPasses = config->radiosityRenderPasses;
	CPostEffects::m_RadiosityIntensity = config->radiosityIntensity;

	CPostEffects::m_colourLeftUOffset = config->offLeft;
	CPostEffects::m_colourRightUOffset = config->offRight;
	CPostEffects::m_colourTopVOffset = config->offTop;
	CPostEffects::m_colourBottomVOffset = config->offBottom;

	if(config->grainFilter == 0){
		CPostEffects::m_InfraredVisionGrainStrength = 0x18;
		CPostEffects::m_NightVisionGrainStrength = 0x10;
	}else{
		CPostEffects::m_InfraredVisionGrainStrength = 0x40;
		CPostEffects::m_NightVisionGrainStrength = 0x30;
	}

	CPostEffects::m_bYCbCrFilter = config->bYCbCrFilter;
	CPostEffects::m_lumaScale = config->lumaScale;
	CPostEffects::m_lumaOffset = config->lumaOffset;
	CPostEffects::m_crScale = config->crScale;
	CPostEffects::m_crOffset = config->crOffset;
	CPostEffects::m_cbScale = config->cbScale;
	CPostEffects::m_cbOffset = config->cbOffset;

	// night vision ambient green
	// not if this is the correct switch, maybe ps2ModulateWorld?
	//if(config->nightVision == 0)
	//	Patch<float>(0x735F8B, 0.4f);
	//else
	//	Patch<float>(0x735F8B, 1.0f);

	//*(int*)0x8D37D0 = config->detailedWaterDist;

	// how to handle forced z-test in PC version
	// W3 (docs/reports/legacy-faithful-plan.md §2.0): legacyFaithful never
	// writes the 0x6FB17C NOP/Patch pair; coronaZtest is pinned to -1 by the
	// effective override block and this gate is defence in depth.
	switch(config->coronaZtest){
	case 0:
		// Disable (PS2)
		if(!config->legacyFaithful)
			Nop(0x6FB17C, 3);
		break;
	case 1:
		// Enable (PC)
		if(!config->legacyFaithful){
			Patch(0x6FB17C + 0, (uint8)0xFF);
			Patch(0x6FB17C + 1, (uint8)0x51);
			Patch(0x6FB17C + 2, (uint8)0x20);
		}
		break;
	case -1:
		// don't touch
		break;
	}

}

// UI preset name normalizer (INI key ui_preset). Strips surrounding quotes/ASCII
// whitespace, matches case-insensitively, and maps aliases to the canonical
// token stored in Config::uiPreset[16]. Unknown non-empty values fall back to
// "SA" with a one-shot receipt (safe default; no heap, bounded copies).
static void
normalizeUiPresetName(const char *in, char out[16])
{
	const char *s = in ? in : "";
	while(*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
	size_t len = strlen(s);
	while(len > 0 && (s[len-1] == ' ' || s[len-1] == '\t' || s[len-1] == '\r' || s[len-1] == '\n'))
		len--;
	if(len >= 2 && ((s[0] == '"' && s[len-1] == '"') || (s[0] == '\'' && s[len-1] == '\''))){
		s++; len -= 2;
		while(len > 0 && (*s == ' ' || *s == '\t')){ s++; len--; }
		while(len > 0 && (s[len-1] == ' ' || s[len-1] == '\t')) len--;
	}
	char tmp[32];
	size_t n = len < (sizeof(tmp) - 1) ? len : (sizeof(tmp) - 1);
	for(size_t i = 0; i < n; i++){
		char ch = s[i];
		tmp[i] = (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
	}
	tmp[n] = '\0';
	char compact[32]; size_t j = 0;
	for(size_t i = 0; tmp[i] != '\0' && j + 1 < sizeof(compact); i++){
		if(tmp[i] == ' ' || tmp[i] == '\t' || tmp[i] == '_' || tmp[i] == '-') continue;
		compact[j++] = tmp[i];
	}
	compact[j] = '\0';

	const char *canon = NULL;
	if(compact[0] == '\0' || strcmp(compact, "SA") == 0 || strcmp(compact, "SANANDREAS") == 0 ||
	   strcmp(compact, "CLASSIC") == 0 || strcmp(compact, "GTASA") == 0)
		canon = "SA";
	else if(strcmp(compact, "V") == 0 || strcmp(compact, "GTAV") == 0 || strcmp(compact, "GTA5") == 0 ||
	        strcmp(compact, "GTA5V") == 0 || strcmp(compact, "GTAVI") == 0)
		canon = "V";

	if(canon == NULL){
		canon = "SA";
		if(dbglog_first("UISkin.uiPreset.unknown"))
			dbglog("[UISkin] unknown ui_preset value '%.*s' -> fallback SA", (int)n, tmp);
	}
	strncpy(out, canon, 15);
	out[15] = '\0';
}

// Normalize raw -> out[16] (bounded; idempotent on an already-normalized value).
static void
setUiPreset(char out[16], const char *raw)
{
	char normalized[16];
	normalizeUiPresetName(raw, normalized);
	strncpy(out, normalized, 15);
	out[15] = '\0';
}

static void
clampUiRadarConfig(Config *c)
{
	if(!c) return;
	c->uiRadarSquare  = clampInt(c->uiRadarSquare,  -1, 1);
	c->uiRadarOverlay = clampInt(c->uiRadarOverlay, -1, 1);
	c->uiRadarCompass = clampInt(c->uiRadarCompass, -1, 1);
}

static void
clampUiSkinConfig(Config *c)
{
	if(!c) return;
	c->customSkinning = clampInt(c->customSkinning, 0, 1);
	setUiPreset(c->uiPreset, c->uiPreset);
	clampUiRadarConfig(c);
}

// ---- [Race] / [World] config sanitise + clamp (R03) ----
// Bounded dir-name sanitiser: strips quotes/ASCII whitespace, rejects empty,
// absolute (leading / or \), any ':' (drive) or any ".." component, then
// falls back to `fallback`. Always NUL-terminates out[64].
static void
sanitizeRaceWorldDirName(const char *in, const char *fallback, char out[64])
{
	const char *fb = (fallback && fallback[0]) ? fallback : "race";
	const char *s = in ? in : "";
	while(*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
	size_t len = strlen(s);
	while(len > 0 && (s[len-1] == ' ' || s[len-1] == '\t' || s[len-1] == '\r' || s[len-1] == '\n'))
		len--;
	if(len >= 2 && ((s[0] == '"' && s[len-1] == '"') || (s[0] == '\'' && s[len-1] == '\''))){
		s++; len -= 2;
		while(len > 0 && (*s == ' ' || *s == '\t')){ s++; len--; }
		while(len > 0 && (s[len-1] == ' ' || s[len-1] == '\t')) len--;
	}
	char tmp[64];
	size_t n = len < (sizeof(tmp) - 1) ? len : (sizeof(tmp) - 1);
	for(size_t i = 0; i < n; i++) tmp[i] = s[i];
	tmp[n] = '\0';

	bool bad = (tmp[0] == '\0');
	if(!bad){
		if(tmp[0] == '/' || tmp[0] == '\\') bad = true;
		for(size_t i = 0; tmp[i] != '\0' && !bad; i++){
			if(tmp[i] == ':') bad = true;
			if(tmp[i] == '.' && tmp[i+1] == '.') bad = true;
		}
	}
	const char *use = bad ? fb : tmp;
	strncpy(out, use, 63);
	out[63] = '\0';
}

// Clamp/sanitise [Race]/[World] keys in place (INI load, reload, save).
// No allocations; NaN-safe float clamp (NaN fails comparisons).
static void
clampRaceWorldConfig(Config *c)
{
	if(!c) return;
	c->raceEnable = clampInt(c->raceEnable, 0, 1);
	c->raceUnlockMode = clampInt(c->raceUnlockMode, 0, 2);
	c->raceHudEnable = clampInt(c->raceHudEnable, 0, 1);
	c->raceRouteLineEnable = clampInt(c->raceRouteLineEnable, 0, 1);
	c->raceUnits = clampInt(c->raceUnits, 0, 1);	// 0=km/h, 1=mph (plan §5.4/§8.2)
	c->raceDifficulty = clampInt(c->raceDifficulty, 0, 2);	// 0 easy,1 normal,2 hard
	c->raceOpponentsEnable = clampInt(c->raceOpponentsEnable, 0, 1);
	c->raceRubberbandEnable = clampInt(c->raceRubberbandEnable, 0, 1);
	// NaN/range clamp (hardening): NaN fails >= so falls through to default.
	if(!(c->raceRubberbandStrength >= 0.0f)) c->raceRubberbandStrength = 0.0f;
	if(c->raceRubberbandStrength > 1.0f) c->raceRubberbandStrength = 1.0f;
	if(c->raceProgress < 0) c->raceProgress = 0;
	c->raceGateDebug = clampInt(c->raceGateDebug, 0, 1);
	c->worldAssetPackEnable = clampInt(c->worldAssetPackEnable, 0, 1);
	c->worldZoneEnable = clampInt(c->worldZoneEnable, 0, 1);
	c->betaRestoreEnable = clampInt(c->betaRestoreEnable, 0, 1);

	{
		char dirBuf[64];
		sanitizeRaceWorldDirName(c->raceDataDir, "race", dirBuf);
		strncpy(c->raceDataDir, dirBuf, 63); c->raceDataDir[63] = '\0';
		sanitizeRaceWorldDirName(c->worldDataDir, "asset_packs", dirBuf);
		strncpy(c->worldDataDir, dirBuf, 63); c->worldDataDir[63] = '\0';
	}
}

// Env reflection sliders are hard-ranged [0..0.4] (ImGui sliders in
// debugmenu_ui.cpp; readIni clamps at load too). Single source of truth for
// that range, applied at INI load (readIniFile), after every reload/
// setConfig (refreshIni) and before every save (saveConfigTo) — no path can
// carry >0.4 into memory or onto disk (screenshot m0116 showed 2.700).
//
// DEFAULT RECONCILIATION: vehEnvIntensity's INI read default is 0.4 (see the
// read site in readIniFile), the same as this ceiling and the menu reset
// default (debugmenu_ui.cpp:4088). It used to declare 1.0 for non-legacy
// INIs, which was unreachable: every load re-pinned it here and logged a
// clamp. This clamp STAYS as the safety net for hand-edited INIs.
static void
clampEnvSliderRanges(Config *c)
{
	if(!c)
		return;
	if(!c->legacyCompat && (c->envFresnel < 0.0f || c->envFresnel > 0.4f)){
		if(dbglog_throttle("envf_clamp"))
			dbglog("envFresnel=%.4f outside [0..0.4], clamping", c->envFresnel);
		c->envFresnel = (c->envFresnel < 0.0f) ? 0.0f : 0.4f;
	}
	// [0..0.4] is the physical range (menu slider + reset default 0.4; useful
	// values bottom out near 0.02). The read-site default is 0.4 too, so this
	// only fires on a hand-edited INI.
	if(c->vehEnvIntensity < 0.0f || c->vehEnvIntensity > 0.4f){
		if(dbglog_throttle("envi_clamp"))
			dbglog("vehEnvIntensity=%.4f outside [0..0.4], clamping", c->vehEnvIntensity);
		c->vehEnvIntensity = (c->vehEnvIntensity < 0.0f) ? 0.0f : 0.4f;
	}
}

// Tonemap exposure + user-curve bounds (ImGui sliders in debugmenu_ui.cpp:
// Min Exposure [-0.5..0.5], Max Exposure ends at 1.0, both floors -0.5 for
// deliberate darkening; then Min <= Max enforced by pinning min = max;
// curve lows/highs [-1..1], curve mid [0..1]). Same env-clamp pattern:
// applied at INI load (readIniFile), after every reload/setConfig
// (refreshIni) and before every save (saveConfigTo) so no path persists
// out-of-range values (INI read default for max was 2.0).
static void
clampTonemapExposureRanges(Config *c)
{
	if(!c)
		return;
	if(c->tonemapMinExposure < -0.5f || c->tonemapMinExposure > 0.5f){
		if(dbglog_throttle("tmin_clamp"))
			dbglog("tonemapMinExposure=%.4f outside [-0.5..0.5], clamping", c->tonemapMinExposure);
		c->tonemapMinExposure = (c->tonemapMinExposure < -0.5f) ? -0.5f : 0.5f;
	}
	if(c->tonemapMaxExposure < -0.5f || c->tonemapMaxExposure > 1.0f){
		if(dbglog_throttle("tmax_clamp"))
			dbglog("tonemapMaxExposure=%.4f outside [-0.5..1.0], clamping", c->tonemapMaxExposure);
		c->tonemapMaxExposure = (c->tonemapMaxExposure < -0.5f) ? -0.5f : 1.0f;
	}
	// Enforce Min <= Max AFTER both are in range (pin min = max) — HLSL
	// clamp(x, min, max) is undefined when min > max.
	if(c->tonemapMinExposure > c->tonemapMaxExposure){
		if(dbglog_throttle("texp_order"))
			dbglog("tonemapMin>Max (%.3f > %.3f), pinning min = max",
				c->tonemapMinExposure, c->tonemapMaxExposure);
		c->tonemapMinExposure = c->tonemapMaxExposure;
	}
	// User pivot curve (TonemapPass c8): identity defaults 0/0/0.5
	if(c->tonemapCurveLows < -1.0f || c->tonemapCurveLows > 1.0f){
		if(dbglog_throttle("tclow_clamp"))
			dbglog("tonemapCurveLows=%.4f outside [-1..1], clamping", c->tonemapCurveLows);
		c->tonemapCurveLows = (c->tonemapCurveLows < -1.0f) ? -1.0f : 1.0f;
	}
	if(c->tonemapCurveHighs < -1.0f || c->tonemapCurveHighs > 1.0f){
		if(dbglog_throttle("tchig_clamp"))
			dbglog("tonemapCurveHighs=%.4f outside [-1..1], clamping", c->tonemapCurveHighs);
		c->tonemapCurveHighs = (c->tonemapCurveHighs < -1.0f) ? -1.0f : 1.0f;
	}
	if(c->tonemapCurveMid < 0.0f || c->tonemapCurveMid > 1.0f){
		if(dbglog_throttle("tcmid_clamp"))
			dbglog("tonemapCurveMid=%.4f outside [0..1], clamping", c->tonemapCurveMid);
		c->tonemapCurveMid = (c->tonemapCurveMid < 0.0f) ? 0.0f : 1.0f;
	}
	// HIGH-3: adaptSpeed/keyStrength rode the same function's call sites
	// (load :~1891 / refreshIni / saveConfigTo) but were never clamped —
	// ranges match the ImGui sliders + legacy DebugMenu entries
	// (debugmenu_ui :225-226, :605-606).
	if(c->tonemapAdaptSpeed < 0.01f || c->tonemapAdaptSpeed > 1.0f){
		if(dbglog_throttle("tspd_clamp"))
			dbglog("tonemapAdaptSpeed=%.4f outside [0.01..1.0], clamping", c->tonemapAdaptSpeed);
		c->tonemapAdaptSpeed = (c->tonemapAdaptSpeed < 0.01f) ? 0.01f : 1.0f;
	}
	if(c->tonemapKeyStrength < 0.0f || c->tonemapKeyStrength > 1.0f){
		if(dbglog_throttle("tkey_clamp"))
			dbglog("tonemapKeyStrength=%.4f outside [0..1], clamping", c->tonemapKeyStrength);
		c->tonemapKeyStrength = (c->tonemapKeyStrength < 0.0f) ? 0.0f : 1.0f;
	}
}

// ssaoPower is a gamma on occlusion (SSAO.hlsl pow(occlusion, power); both
// draw paths read it as `>0 ? v : 2.0` fallback). User's 9.237 amplified
// mild occlusion into hard object-shaped darkening (screenshot report) —
// clamp to [0.5..4.0] at INI load, refreshIni and saveConfigTo, same
// pattern as clampEnvSliderRanges / clampTonemapExposureRanges.
static void
clampSsaoPower(Config *c)
{
	if(!c)
		return;
	if(c->ssaoPower < 0.5f || c->ssaoPower > 4.0f){
		if(dbglog_throttle("ssaop_clamp"))
			dbglog("ssaoPower=%.4f outside [0.5..4.0], clamping", c->ssaoPower);
		c->ssaoPower = (c->ssaoPower < 0.5f) ? 0.5f : 4.0f;
	}
}

// Chrome breakdown (Part B/C) — same clamp-wave pattern as clampSsaoPower:
// six new fields, sane ranges asserted at load/reload/save/menu so no writer
// (legacy DebugMenu, hand-edited INI) can leave the sliders displaying (or the
// shader consuming) garbage. vehAutoChrome is a bool (0/1 pin).
static void
clampChromeParams(Config *c)
{
	if(!c)
		return;
	struct { float *v; float lo; float hi; const char *tag; } ranges[] = {
		{ &c->chromeF0,        0.0f, 1.0f, "chromeF0" },
		{ &c->chromeGloss,     0.0f, 1.0f, "chromeGloss" },
		{ &c->chromeMetallic,  0.0f, 1.0f, "chromeMetallic" },
		{ &c->chromeEnvBoost,  0.0f, 4.0f, "chromeEnvBoost" },
		{ &c->chromeClearcoat, 0.0f, 1.0f, "chromeClearcoat" },
	};
	for(auto &r : ranges){
		if(*r.v < r.lo || *r.v > r.hi){
			if(dbglog_throttle("chrome_clamp"))
				dbglog("%s=%.4f outside [%.1f..%.1f], clamping", r.tag, *r.v, r.lo, r.hi);
			*r.v = (*r.v < r.lo) ? r.lo : r.hi;
		}
	}
	if(c->vehAutoChrome != 0 && c->vehAutoChrome != 1){
		if(dbglog_throttle("chrome_clamp"))
			dbglog("vehAutoChrome=%d, pinning to 1", c->vehAutoChrome);
		c->vehAutoChrome = 1;
	}
	if(c->vehChromeEnvThreshold < 0.0f){
		if(dbglog_throttle("chrome_clamp"))
			dbglog("vehChromeEnvThreshold=%.4f < 0, clamping", c->vehChromeEnvThreshold);
		c->vehChromeEnvThreshold = 0.0f;
	}
}

// ============================================================
// colorFilterEnable user-intent latch (silent-write self-heal)
// ============================================================
// Bug (2026-10-01 boot log): skygfx.ini colorFilterEnable=1 yet at world
// entry (~frame 1329) the flag flipped to 0 with NO reload/preset/save
// activity in the log — a silent in-memory write. Exhaustive audit found
// only ONE named writer (readIniFile below) plus the debug-menu row; the
// remaining candidates are memory-level (pre-fix-6 duplicate
// `##ini_colorFilterEnable` ImGui rows, external debugmenu.asi, foreign
// stomp). Fix requirement: the user's INI value must persist across world
// entry and no path may override it (pipeline=Mobile must NOT zero it).
//
// Pattern is the established env-clamp convention (assert at load /
// per-frame / before save): legitimate writers record USER INTENT, and
// derivePipelineFromPipes (already every-frame from ColourFilter_switch)
// repairs any divergent value and logs the event — which also pins the
// true writer's timing on the next repro.
static RwBool s_cfEnableUser[10];	// user intent per configs[] slot
static bool  s_cfEnableSeen[10];	// slot has a recorded intent yet

// Legitimate writer recorder: readIniFile (INI load/reload) and the
// debug-menu row's onEdit. Writes through to the live value as well.
void
cfEnableSetUserIntent(Config *c, RwBool v)
{
	if(!c)
		return;
	int slot = (int)(c - configs);
	if(slot >= 0 && slot < 10){
		s_cfEnableUser[slot] = v;
		s_cfEnableSeen[slot] = true;
	}
	c->colorFilterEnable = v;
}

// Repair a silently-diverged flag back to user intent (no-op when they
// agree or the slot has no recorded intent). Called every frame from
// derivePipelineFromPipes and before every saveConfigTo write-back.
void
cfEnableHeal(Config *c)
{
	if(!c)
		return;
	int slot = (int)(c - configs);
	if(slot < 0 || slot >= 10 || !s_cfEnableSeen[slot])
		return;
	if(c->colorFilterEnable != s_cfEnableUser[slot]){
		if(dbglog_throttle("cfenable_guard"))
			dbglog("[Config] colorFilterEnable=%d diverged from user intent %d — silent write repaired (slot %d)",
				(int)c->colorFilterEnable, (int)s_cfEnableUser[slot], slot);
		c->colorFilterEnable = s_cfEnableUser[slot];
	}
}

// derivePipelineFromPipes — pipe-conjunction fix #4.
//
// config->pipeline is locked from the INI `pipeline` key ONCE at load
// (readIniFile) but buildingPipe/vehiclePipe can change independently
// afterwards: INI buildingPipe/vehiclePipe overrides, quality preset cases,
// ImGui combos, legacy DebugMenu vars, menu_inject cycles, ApplyPreset (Style
// combo). Pipeline-keyed gates then run against a STALE pipeline: postfx
// ColourFilter PBR force, the timecycle gate, the load-time PBR colour-filter
// force, and the PIPELINE_MOBILE light mult. Re-derive pipeline from ground
// truth (the actual pipes).
//
// Combo -> pipeline mapping (ordered, first match wins):
//   0. gta5Mode set (dedicated GTA V mode)              -> PIPELINE_GTA5
//   1. building=GTAIV (any vehicle)                     -> PIPELINE_GTAIV
//   2. vehicle=GTAIV AND building in {PS2, Xbox}        -> PIPELINE_GTAIV
//      (either pipe GTAIV with a PS2-ish partner; rule 1 covers both-GTAIV
//       and IV building + exotic vehicle such as Modern/Mobile)
//   3. building=PBR (incl. both-PBR with vehicle=Modern)-> PIPELINE_PBR
//      (PBR building dominates a mixed combo; a lone GTAIV vehicle under a
//       PBR building does NOT override the PBR gates — PBR isn't "PS2-ish")
//   4. building=Xbox AND vehicle=Mobile (mobile lock)   -> PIPELINE_MOBILE
//   5. building=Xbox (any other vehicle)                -> PIPELINE_XBOX
//   6. building=PS2 (any non-GTAIV vehicle)             -> PIPELINE_PS2
//   7. otherwise (unknown/out-of-range)                 -> PIPELINE_PBR
//      (matches the pipelineMap "" default at :1464; derives the pipeline
//       value ONLY — the PBR pipe/filter lock below never fires on this
//       fallback, it is reserved for the explicit rule 3)
// All six INI `pipeline=` locked presets map to THEMSELVES — derive is an
// identity for coherent configs; only divergent pipe states change.
//
// colorFilter: only the PBR->MODERN force is re-derived (mirrors load and the
// postfx safety net). Non-PBR families NEVER touch colorFilter — it is an
// independent user/preset/INI choice (presets set it alongside their pipes).
// The IV grade enable is an ordinary effect bool owned by the INI/preset
// reads (readIniFile), never by this derivation.

void
derivePipelineFromPipes(Config *c)
{
	if(!c)
		return;

	// colorFilterEnable self-heal first (see latch block above): repair any
	// silent write BEFORE the per-frame gates below consume the flag. This
	// is the world-entry coverage — derive runs every frame from
	// ColourFilter_switch, so a world-entry stomp cannot survive a frame.
	cfEnableHeal(c);

	int bp = c->buildingPipe;
	int vp = c->vehiclePipe;

	// --- mapping table (ordered, first match wins — see header) ---
	int derived;
	int rule = 0;	// which rule matched (0..7; 0 = GTA V mode): the PBR lock
					// below fires ONLY on the explicit PBR rule (3), never on
					// the rule-7 fallback — a fallback PBR must not stomp
					// user pipes.
	if(c->gta5Mode){
		derived = PIPELINE_GTA5; rule = 0;	// rule 0: dedicated GTA V mode owns the pipeline
	}else if(bp == BUILDING_GTAIV){
		derived = PIPELINE_GTAIV; rule = 1;	// rule 1
	}else if(vp == CAR_GTAIV && (bp == BUILDING_PS2 || bp == BUILDING_XBOX)){
		derived = PIPELINE_GTAIV; rule = 2;	// rule 2: either GTAIV + PS2-ish partner
	}else if(bp == BUILDING_PBR){
		derived = PIPELINE_PBR; rule = 3;	// rule 3: both-PBR + PBR-building mixed
	}else if(bp == BUILDING_XBOX && vp == CAR_MOBILE){
		derived = PIPELINE_MOBILE; rule = 4;	// rule 4: canonical mobile lock combo
	}else if(bp == BUILDING_XBOX){
		derived = PIPELINE_XBOX; rule = 5;	// rule 5: building family
	}else if(bp == BUILDING_PS2){
		derived = PIPELINE_PS2; rule = 6;	// rule 6: building family
	}else{
		derived = PIPELINE_PBR; rule = 7;	// rule 7: unknown/out-of-range -> PBR default
	}

	if(c->pipeline != derived){
		if(dbglog_throttle("pipe_derive"))
			dbglog("[Config] pipeline re-derived %d -> %d (buildingPipe=%d vehiclePipe=%d)",
				c->pipeline, derived, bp, vp);
		c->pipeline = derived;
	}

	// PBR family is a LOCKED combo: the pipeline map (readIniFile :2170-2173)
	// pairs BUILDING_PBR with CAR_MODERN and COLORFILTER_MODERN. A divergent
	// pipe state used to leave PBR selected while the vehicle pipe stayed
	// Mobile(4) (log skygfx_dbg.log:5059: `pipeline re-derived 4 -> 0
	// (buildingPipe=3 vehiclePipe=4)`), so the PBR vehicle callbacks never
	// ran. Re-select the mapped pair whenever PBR wins the derivation.
	//
	// GATED on the matched rule: only the EXPLICIT PBR rule (3, building
	// pipe is BUILDING_PBR) may fire the lock. The rule-7 fallback (unknown/
	// out-of-range buildingPipe) derives PBR as the pipeline default but must
	// NEVER force-rewrite the pipes/filter — stomping a coherent user config
	// (e.g. INI vehiclePipe=Mobile) on a garbage building value parked the
	// rewrite permanently: after the user cycled buildingPipe away, the
	// forced CAR_MODERN/colorFilter never reverted (skygfx_dbg.log:19228/
	// :20250/:26466 episode). Genuine rule-3 PBR derivation keeps the force
	// (never-revert).
	if(derived == PIPELINE_PBR && rule == 3){
		if(c->buildingPipe != BUILDING_PBR){
			if(dbglog_throttle("pipe_derive"))
				dbglog("[Config] PBR selected -> buildingPipe %d -> %d", c->buildingPipe, BUILDING_PBR);
			c->buildingPipe = BUILDING_PBR;
		}
		if(c->vehiclePipe != CAR_MODERN){
			if(dbglog_throttle("pipe_derive"))
				dbglog("[Config] PBR selected -> vehiclePipe %d -> %d", c->vehiclePipe, CAR_MODERN);
			c->vehiclePipe = CAR_MODERN;
		}
		c->colorFilter = COLORFILTER_MODERN;
		bp = c->buildingPipe;
		vp = c->vehiclePipe;
	}
}

// ===== Utility Noise Texture (global, not per-config) =====
// [General] NoiseQuality -> noise tile resolution: 0->32, 1->128, 2->512,
// >=3->1024, default 0. Parsed in readIniFile below, APPLIED in refreshIni()
// (the shared readIni/readInis/F11-reload/loadConfigFile path) so raster
// creation never runs from the DllMain-time readIni — RW must be up.
// refreshIni regenerates ONLY when the resolution actually changed or
// g_pUtilityNoise == nullptr (effects-menu-overhaul.md §2).
static int g_noiseQuality = 0;

static int
utilityNoiseResForQuality(int quality)
{
	if(quality <= 0) return 32;
	if(quality == 1) return 128;
	if(quality == 2) return 512;
	return 1024;
}

void
refreshIni(void)
{
	clampEnvSliderRanges(config);		// re-assert after every reload/setConfig
	clampTonemapExposureRanges(config);
	clampSsaoPower(config);
	clampChromeParams(config);
	clampUiSkinConfig(config);		// UI skin: customSkinning 0/1, uiPreset normalized + radar accommodations
	if(config && dbglog_first("UISkin"))
		dbglog("[UISkin] customSkinning=%d ui_preset=\"%s\"",
			config->customSkinning, config->uiPreset);
	if(config && dbglog_first("UISkin.radar"))
		dbglog("[UISkin] radar cfg square=%d overlay=%d compass=%d",
			config->uiRadarSquare, config->uiRadarOverlay, config->uiRadarCompass);
	clampRaceWorldConfig(config);		// [Race]/[World]: clamp + sanitise dirs (no .. / abs / ':')
	if(config && dbglog_first("RaceWorldCfg")){
		char raceDir[64]; char worldDir[64];
		sanitizeRaceWorldDirName(config->raceDataDir, "race", raceDir);
		sanitizeRaceWorldDirName(config->worldDataDir, "asset_packs", worldDir);
		dbglog("[RaceWorldCfg] raceEnable=%d unlockMode=%d raceDir=\"%s\" worldPacks=%d zones=%d beta=%d worldDir=\"%s\"",
			config->raceEnable, config->raceUnlockMode, raceDir,
			config->worldAssetPackEnable, config->worldZoneEnable, config->betaRestoreEnable, worldDir);
	}
	// Q28/Q24/Q30/Q43: 0/1 legacy levers; clamp after every reload/setConfig.
	clampLegacyLevers(config);
	// Texture pattern breakup (de-tile): re-assert the 0/1 + 0..1 clamps
	// after every reload/setConfig, then a CHANGE-ONLY receipt (never per
	// frame): first apply and every value change only.
	clampDetileConfig(config);
	clampDetailMapIntensity(config);
	clampAnisoLevel(config);
	{
		static int s_lastDetileOn = -1;
		static float s_lastDetileStr = -1.0f;
		if(config && (s_lastDetileOn != config->textureDetile ||
		              !(s_lastDetileStr == config->textureDetileStrength))){
			s_lastDetileOn = config->textureDetile;
			s_lastDetileStr = config->textureDetileStrength;
			dbglog("[Detile] cfg on=%d strength=%.2f eff=%.2f",
				config->textureDetile, (double)config->textureDetileStrength,
				(double)SkyDetileStrength(config));
		}
	}

	// Utility Noise Texture (§2): regenerate ONLY when the resolution
	// actually changed or the texture is missing. Covers startup
	// (afterStreamIni -> readInis -> here, even with no INI key = default 0
	// -> 32x32) and F11 reload alike. RefreshIni only ever runs with RW up,
	// and the call itself re-guards on d3d9device.
	{
		int noiseRes = utilityNoiseResForQuality(g_noiseQuality);
		if(g_pUtilityNoise == nullptr || g_CurrentNoiseSize != noiseRes)
			GenerateUtilityTexture(noiseRes);
	}

	// Pipe-conjunction #4 piggyback: every reload/setConfig/named-config
	// load re-derives pipeline/colorFilter from the actual pipes - this is
	// also what covers ApplyPreset/menu_inject writers.
	derivePipelineFromPipes(config);
	if(config)
		dbglog("[IVGrade] enable=%d mask=0x%02X",
			config->ivGradeEnable ? 1 : 0, (unsigned)(config->ivGradeMask & 0xFF));
	resetValues();
	// W14 (docs/reports/legacy-faithful-plan.md §2.0): legacyFaithful never
	// enables the interior sun bracket (m_VectorToSun / six basis arrays keep
	// their vanilla outdoor values indoors).
	if(config && config->legacyFaithful)
		InteriorShadows_SetEnabled(false);
	// Sun shadow map M1: push the resolved config toggle into the module
	// (default 0 = off -> every SunShadow_* entry point is a no-op, no device
	// work). Bounded receipt: one line on first apply and on every change.
	{
		const int ssEn = (config && config->sunShadowEnable) ? 1 : 0;
		SunShadow_SetEnabled(ssEn != 0);
		static int s_lastSunShadowEnable = -1;
		if(s_lastSunShadowEnable != ssEn){
			s_lastSunShadowEnable = ssEn;
			dbglog("[SunShadow] wiring: enable=%d %s", ssEn,
			       ssEn ? "(caster+composite on; PBR building + quarter-res prepass depth)"
			            : "(off: no device work)");
		}
	}
	refreshMenu();
}

/*void (*StartWaterRender)(void);
void
StartWaterRender_hook(void)
{
	RwD3D9SetPixelShader(simplePS);
	gpCurrentPixelShaderForDefaultCallbacks = simplePS;
	StartWaterRender();
}

void (*EndWaterRender)(void);
void
EndWaterRender_hook(void)
{
	EndWaterRender();
}*/

// not working yet
//void __declspec(naked) selectVM(void)
//{
//	_asm {
//		test	[esp+0x20],1
//		jz	window
//
//		push 0x7463B8
//		retn
//
//	window:
//		push 0x7462C5
//		retn
//	}
//}






BOOL FileExists(LPCTSTR szPath)
{
	DWORD dwAttrib = GetFileAttributes(szPath);
	return dwAttrib != INVALID_FILE_ATTRIBUTES && 
		   !(dwAttrib & FILE_ATTRIBUTE_DIRECTORY);
}

struct StrAssoc
{
	const char *key;
	int val;

	static int get(StrAssoc *desc, const char *key);
};
int
StrAssoc::get(StrAssoc *desc, const char *key)
{
	for(; desc->key[0] != '\0'; desc++)
		if(strcmpi(desc->key, key) == 0)
			return desc->val;
	return desc->val;
}

void
findInis(void)
{
	char modulePath[MAX_PATH];
	// GetModuleFileName returns 0 on failure and leaves the buffer undefined;
	// a short/full path would also make the nLen-1..nLen-4 rewrites below write
	// outside the buffer. Bail out (no numbered INIs) in either case.
	DWORD mlen = GetModuleFileName(dllModule, modulePath, MAX_PATH);
	numConfigs = 0;
	if(mlen == 0 || mlen >= MAX_PATH)
		return;
	size_t nLen = strlen(modulePath);
	if(nLen < 4 || nLen + 1 >= MAX_PATH)
		return;
	modulePath[nLen+1] = L'\0';
	modulePath[nLen] = L'i';
	modulePath[nLen-1] = L'n';
	modulePath[nLen-2] = L'i';
	modulePath[nLen-3] = L'.';
	modulePath[nLen-4] = '1';

	while(numConfigs < 9 && FileExists(modulePath)){
		modulePath[nLen-4]++;
		numConfigs++;
	}
}

int
readhex(const char *str)
{
	int n = 0;
	if(str && *str){
		unsigned u = 0;
		if(sscanf(str, "%X", &u) == 1)
			n = (int)u;
	}
	return n;
}

int
readint(const std::string &s, int default = 0)
{
	try{
		return std::stoi(s);
	}catch(...){
		return default;
	}
}

float
readfloat(const std::string &s, float default = 0)
{
	try{
		float v = std::stof(s);
		// std::stof accepts "nan"/"inf"/"-inf": a non-finite INI value would
		// poison any shader constant or device parameter it reaches (NaN
		// propagates as black / undefined clamps in SM3.0). Reject to the
		// caller's default, like a parse failure.
		if(!isFiniteFloat(v))
			return default;
		return v;
	}catch(...){
		return default;
	}
}

// Value stored for an overridden WaterProfile field (mask bit n = field n).
// Mirrors WaterOverrides::SetOverride in waterPipe.h one to one; used by
// saveConfigTo to serialize the hidden waterOverrides key.
static float
WaterOverrideValue(const WaterOverrides &ov, WaterProfileField f)
{
	switch(f){
	case WATER_FIELD_LAYER1_SCALE:      return ov.values.layer1Scale;
	case WATER_FIELD_LAYER2_SCALE:      return ov.values.layer2Scale;
	case WATER_FIELD_FLOW1_U:           return ov.values.flow1U;
	case WATER_FIELD_FLOW1_V:           return ov.values.flow1V;
	case WATER_FIELD_FLOW2_U:           return ov.values.flow2U;
	case WATER_FIELD_FLOW2_V:           return ov.values.flow2V;
	case WATER_FIELD_LAYER1_AMP:        return ov.values.layer1Amp;
	case WATER_FIELD_LAYER2_AMP:        return ov.values.layer2Amp;
	case WATER_FIELD_LAYER_BLEND:       return ov.values.layerBlend;
	case WATER_FIELD_FINE_SCALE:        return ov.values.fineScale;
	case WATER_FIELD_FINE_WEIGHT:       return ov.values.fineWeight;
	case WATER_FIELD_CROSS_WEIGHT:      return ov.values.crossWeight;
	case WATER_FIELD_CELL_MASK_POWER:   return ov.values.cellMaskPower;
	case WATER_FIELD_WAVE_MIX:          return ov.values.waveMix;
	case WATER_FIELD_FRESNEL_BIAS:      return ov.values.fresnelBias;
	case WATER_FIELD_FRESNEL_POWER:     return ov.values.fresnelPower;
	case WATER_FIELD_FRESNEL_FLATTEN:   return ov.values.fresnelFlatten;
	case WATER_FIELD_REFL_NORMAL_DAMP:  return ov.values.reflNormalDamp;
	case WATER_FIELD_DIST_FADE_K:       return ov.values.distFadeK;
	case WATER_FIELD_DIST_FADE_FLOOR:   return ov.values.distFadeFloor;
	case WATER_FIELD_SPEC_POWER:        return ov.values.specPowerMul;
	case WATER_FIELD_SPEC_INT:          return ov.values.specIntMul;
	case WATER_FIELD_SPEC_DIST_FADE:    return ov.values.specDistFade;
	case WATER_FIELD_FOAM_GAIN:         return ov.values.foamGain;
	case WATER_FIELD_FOAM_DEPTH_SCALE:  return ov.values.foamDepthScale;
	case WATER_FIELD_FOAM_THRESH:       return ov.values.foamThresh;
	case WATER_FIELD_LEG_OP_EXPONENT:   return ov.values.legOpExponent;
	case WATER_FIELD_LEG_OP_BIAS:       return ov.values.legOpBias;
	case WATER_FIELD_REFRACT_EXPONENT:  return ov.values.refractExponent;
	case WATER_FIELD_PIERCE_SCALE:      return ov.values.pierceScale;
	default:                           return 0.0f;
	}
}

// Read-tracking INI: readIniFile records every key it asks for so the
// unknown-key report at the end can flag INI entries no code path consumes
// (a typo is otherwise silently a default). Key-name based, not
// section-aware: [Ped] foo and [SkyGfx] foo both count as known for `foo`
// because iniGet2 falls back between the two.
struct TrackingIni : public linb::ini
{
	std::set<std::string> readKeys;
	std::string get(const std::string &sect, const std::string &key, const std::string &def)
	{
		readKeys.insert(key);
		return linb::ini::get(sect, key, def);
	}
};

// Set-tracking INI: records whether a set actually changed (or added) a
// value, so saveConfigTo can skip rewriting a file nothing changed in.
struct DirtyIni : public linb::ini
{
	bool dirty;
	DirtyIni() : dirty(false) {}
	void set(const std::string &sect, const std::string &key, const std::string &value)
	{
		auto it = this->find(sect);
		if(it == this->end()){
			dirty = true;
		}else{
			auto kv = it->second.find(key);
			if(kv == it->second.end() || kv->second != value)
				dirty = true;
		}
		linb::ini::set(sect, key, value);
	}
};

// Atomic INI write: linb::ini::write_file is a bare fopen("w") that truncates
// the live config in place, so a crash mid-write leaves a half-written INI.
// Serialize to <path>.tmp and MoveFileEx it over the original (atomic on
// NTFS); fall back to the direct write if the rename is refused.
static bool
writeIniAtomic(linb::ini &cfg, const char *path)
{
	char tmp[MAX_PATH + 8];
	int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	if(n <= 0 || n >= (int)sizeof(tmp))
		return cfg.write_file(path);
	if(!cfg.write_file(tmp))
		return cfg.write_file(path);	// tmp unwritable: keep the old direct-write path
	if(!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)){
		DeleteFileA(tmp);
		return cfg.write_file(path);
	}
	return true;
}

// Lane-section reads (m0197 contract): a section value wins; a missing one
// falls back to [SkyGfx] <key>; neither present -> caller default.
// Templated on the INI type so TrackingIni above can observe these reads.
template<class Ini>
static std::string
iniGet2(Ini &cfg, const char *section, const char *key)
{
	std::string v = cfg.get(section, key, "");
	if(v.empty())
		v = cfg.get("SkyGfx", key, "");
	return v;
}

template<class Ini>
static int
readint2(Ini &cfg, const char *section, const char *key, int def)
{
	return readint(iniGet2(cfg, section, key), def);
}

template<class Ini>
static float
readfloat2(Ini &cfg, const char *section, const char *key, float def)
{
	return readfloat(iniGet2(cfg, section, key), def);
}

// ---- [IniOverride] receipt ------------------------------------------------
// Diagnostic ONLY (never writes a config value): after ApplyPreset has seeded
// the config, an explicitly-read key reports ONCE when the INI actually
// carries the key AND its parsed value differs from the preset-seeded one.
// `effective` is the value that survives the read (and any clamp right after
// it), so a key the INI sets but a clamp re-pins is visible in one line.
//
// Adding a key = one call at its read site (presetSeed is the Config snapshot
// taken right after ApplyPreset):
//   iniOverrideI(cfg, "SkyGfx", "myIntKey",   presetSeed.myIntKey,   c->myIntKey);
//   iniOverrideF(cfg, "SkyGfx", "myFloatKey", presetSeed.myFloatKey, c->myFloatKey);
template<class Ini>
static void
iniOverrideI(Ini &cfg, const char *section, const char *key, int preset, int effective)
{
	std::string raw = iniGet2(cfg, section, key);
	if(raw.empty())
		return;		// absent key: the read default is the seed, not an override
	int explicitVal = readint(raw, preset);
	if(explicitVal == preset)
		return;
	char tag[64];
	snprintf(tag, sizeof(tag), "iniovr_%s", key);
	if(dbglog_first(tag))
		dbglog("[IniOverride] key=%s preset=%d explicit=%d effective=%d",
			key, preset, explicitVal, effective);
}

template<class Ini>
static void
iniOverrideF(Ini &cfg, const char *section, const char *key, float preset, float effective)
{
	std::string raw = iniGet2(cfg, section, key);
	if(raw.empty())
		return;
	float explicitVal = readfloat(raw, preset);
	if(explicitVal == preset)
		return;
	char tag[64];
	snprintf(tag, sizeof(tag), "iniovr_%s", key);
	if(dbglog_first(tag))
		dbglog("[IniOverride] key=%s preset=%.4f explicit=%.4f effective=%.4f",
			key, preset, explicitVal, effective);
}

// [GTAIV] legacy per-subsystem override parse clamp (-1 absent/unset,
// 0 off, 1 on): the four live keys are migrated into normal fields at load
// and normalised to -1; the four dead keys stay stored as-is.
static int
clampIvSub(int v)
{
	return clampInt(v, -1, 1);
}

// IV grade constants are raw floats straight from the INI: the menu allows
// ivVignetteRadius = 0, readfloat/std::stof accepts "nan"/"inf", and the
// grade shader uses radius as the divisor (rcp(radius)) - one bad constant
// poisons the whole IV pass (iv-settings-audit.md kill path 5). Clamp every
// iv* float at read time to a finite sane range; a non-finite value falls
// back to `defs` (the preset-seeded value the INI read itself used as its
// missing-key default), re-clamped so even a garbage default cannot leave the
// range. Logging is bounded: dbglog_first per key.
//
// ivVignetteRadius physical range [0.05, 2.0] (same range at parse, menu
// edit and draw - postfx.cpp DrawIVGrade, menu_presets.cpp):
//   The embedded libIV IVGrade.hlsl bytecode (postfx.cpp g_ivGradePSBytes)
//   consumes c1.y = radius as a normalised UV-space distance from the screen
//   centre: dist = length(uv - 0.5) (max corner 0.7071) and
//   x = dist * rcp(radius). The bytecode's own RCP/CMP pair substitutes 100
//   for rcp(radius) when radius < 0.01 (shader floor), so [0.05, 2.0] keeps a
//   5x margin above that floor while matching the menu slider and
//   docs/test-plan.md range 0..2 (shipped defaults 0.60 HIGH / 0.70 ULTRA).
static void
clampIvGradeParams(Config *c, const Config *defs)
{
	if(!c || !defs)
		return;
	struct { float *v; float lo; float hi; float def; const char *tag; } ranges[] = {
		{ &c->ivDesaturation,     -1.0f, 1.0f, defs->ivDesaturation,     "ivDesaturation" },
		{ &c->ivGamma,             0.1f, 4.0f, defs->ivGamma,            "ivGamma" },
		{ &c->ivSaturation,       -1.0f, 1.0f, defs->ivSaturation,       "ivSaturation" },
		{ &c->ivCurves,            0.0f, 4.0f, defs->ivCurves,           "ivCurves" },
		{ &c->ivVignetteIntensity, 0.0f, 5.0f, defs->ivVignetteIntensity, "ivVignetteIntensity" },
		{ &c->ivVignetteRadius,    0.05f, 2.0f, defs->ivVignetteRadius,  "ivVignetteRadius" },
		{ &c->ivVignetteContrast,  0.0f, 5.0f, defs->ivVignetteContrast, "ivVignetteContrast" },
		{ &c->ivBloomIntensity,    0.0f, 5.0f, defs->ivBloomIntensity,   "ivBloomIntensity" },
		{ &c->ivExposure,          0.01f, 10.0f, defs->ivExposure,       "ivExposure" },
	};
	for(auto &r : ranges){
		float old = *r.v;
		float nv;
		if(!isFiniteFloat(old))
			nv = r.def;		// NaN/inf parsed by std::stof: reject to the default
		else if(old < r.lo)
			nv = r.lo;
		else if(old > r.hi)
			nv = r.hi;
		else
			continue;
		nv = nv < r.lo ? r.lo : (nv > r.hi ? r.hi : nv);	// default is in range too
		char tag[64];
		snprintf(tag, sizeof(tag), "ivclamp_%s", r.tag);
		if(dbglog_first(tag)){
			if(r.v == &c->ivVignetteRadius)
				dbglog("[IvVignette] raw=%g clamped=%g src=ini", old, nv);
			else
				dbglog("[Config] %s=%g outside [%g..%g], clamped to %g", r.tag, old, r.lo, r.hi, nv);
		}
		*r.v = nv;
	}
}

// [IVDeadKey] receipt for stored-but-unconsumed IV fields.
// ivSaturation / ivCurves have no shader stage (the IV grade PS declares no
// saturation/curves input; postfx.cpp marks bits 5-6 reserved) and
// ivWater / ivShadows / ivPeds / ivWeather have no render consumer
// (the per-subsystem facade was removed in the IV-mode rework; see
// docs/reports/iv-settings-audit.md §1b #15-18 and §4 #3-4). The INI keys
// are still parsed, clamped and saved - never delete user keys - and the
// menu marks the rows [dead] (menu_settings.cpp). One line per dead key is
// emitted at every parse so the log names exactly the inert keys present.
static void
logIvDeadKey(const char *key)
{
	dbglog("[IVDeadKey] key=%s", key);
}

// legacyFaithful effective override block (docs/reports/legacy-faithful-plan.md
// §2.0). Applied IN MEMORY ONLY, after all lever reads and before the INI
// write-back, so the user's INI is never rewritten. legacyFaithful=0 returns
// immediately: every default-path value stays exactly as read.
static void
applyLegacyFaithfulOverrides(Config *c)
{
	if(!c || !c->legacyFaithful)
		return;
	// Pipeline: non-PBR effective selection; vehicle PC is the only
	// byte-faithful vehicle path (veh §"Is the legacy PS2 path…").
	c->pipeline = PIPELINE_PS2;
	c->gta5Mode = 0;
	c->buildingPipe = BUILDING_PS2;
	c->vehiclePipe = CAR_PC;
	// Colour filter / timecyc inputs: F1-F6.
	c->colorFilter = COLORFILTER_PC;
	c->usePCTimecyc = 1;
	c->rgb1Mult = 1.0f;
	c->rgb2Mult = 1.0f;
	// PostFX / water: classic radiosity, no VCS trails, vanilla water,
	// every mod-only effect off.
	c->radiosity = 0;	// "PS2" classic branch
	c->vcsTrails = 0;
	c->waterParallaxEnable = 0;
	c->waterBodyClassify = 0;
	c->grainIntensity = 0.0f;
	c->motionBlurEnable = 0;
	c->heightFogEnable = 0;
	c->godRaysEnable = 0;
	c->sunShaftsEnable = 0;
	c->ssaoEnable = 0;
	c->smaaEnable = 0;
	c->fxaaEnable = 0;
	c->bloomEnable = 0;
	c->dofEnable = 0;
	c->caIntensity = 0.0f;
	c->normalBufferEnable = 0;
	c->grainFilter = 1;	// PC
	c->grainEnable = 1;
	c->nightVision = 1;	// PC
	c->infraredVision = 1;	// PC
	// Ped superset levers off (P5-P8).
	c->sssPostProcessEnable = 0;
	c->sssEnable = 0;
	c->skinEnhanceEnable = 0;
	c->dualPassPed = 0;
	c->dualPassGlobal = 0;
	c->pedOpaqueContract = 0;
	c->pedTexResync = 0;
	c->pedAlphaTestEnable = 0;
	c->pedCullMode = -1;
	// Building levers off (B11, B12).
	c->treeWind = 0;
	c->treeAlphaMipBoost = 1;	// Q28: mip-compensated foliage cutout ref (TAC_FADED PBR foliage); 0 restores pre-Q28. zeroed under legacyFaithful
	c->bldSplatTerrainOnly = 0;	// Q24: default-off lever, zeroed under legacyFaithful
	c->bldTacOpaqueAlphaGuard = 0;	// Q30: legacyFaithful parity forces 0 (default otherwise 1)
	c->ededWindEnable = 0;		// Q43: default-off lever, zeroed under legacyFaithful
	// Texture pattern breakup is a mod-only divergence: legacy-faithful
	// runs the byte-identical vanilla tiling path (gate forced 0 in memory;
	// the user's INI value is never rewritten). SkyDetileStrength() also
	// returns 0 under legacyFaithful as defence in depth.
	c->textureDetile = 0;
	c->dualPassBuilding = 0;
	// Windows / shadows: W3 (coronaZtest=-1, gated patch), W9 (contract off,
	// legacy shadowMode), state shields off (W2, W4-W6, W8). rwFixesEnable and
	// pointLightSpriteFix are deliberately NOT zeroed: they gate hook
	// installation / window-flag bookkeeping kept for crash safety (§4).
	c->coronaZtest = -1;
	c->shadowContractEnable = 0;
	c->shadowMode = 1;
	c->shadowBiasModel = 0;	// model OFF under legacyFaithful (W9 bypass)
	c->coronaBlendShield = 0;
	c->spriteStateShield = 0;
	c->spriteFlushShield = 0;
	c->effectsAlphaBlock = 0;
	// UI skin: legacy-faithful keeps the vanilla SA look (no custom skinning).
	c->customSkinning = 0;
	setUiPreset(c->uiPreset, "SA");
	// Radar accommodations: auto resolves to vanilla when not V / legacy.
	c->uiRadarSquare  = -1;
	c->uiRadarOverlay = -1;
	c->uiRadarCompass = -1;

	// Race / World (R03): legacyFaithful keeps every new expansion gate OFF;
	// other race/world keys keep their safe defaults (clamped/sanitised).
	c->raceEnable = 0;
	c->worldAssetPackEnable = 0;
	c->worldZoneEnable = 0;
	c->betaRestoreEnable = 0;
}

// Parse one INI file into `c`. Shared by readIni (skygfx.ini / skygfxN.ini)
// and loadConfigFile (named configs under configs/).
// Missing-file semantics unchanged: writes the full default INI at that path.
static bool
readIniFile(const char *modulePath, Config *c)
{
	int tmpint;
	if(!modulePath || !c){
		dbglog("skygfx: readIniFile(NULL path=%p cfg=%p) ignored", (const void*)modulePath, (const void*)c);
		return false;
	}
	TrackingIni cfg;
	bool iniExisted = cfg.load_file(modulePath);
	bool iniDirty = !iniExisted;	// fresh INI: the default-write block below always writes
	std::string pipelineRaw = cfg.get("SkyGfx", "pipeline", "");
	bool legacyFlag = (cfg.get("SkyGfx", "legacyCompat", "") == "1");
	bool legacyFlagOff = (cfg.get("SkyGfx", "legacyCompat", "") == "0");
	bool legacyMarkersAbsent =
		pipelineRaw.empty() &&
		cfg.get("SkyGfx", "qualityPreset", "").empty() &&
		cfg.get("SkyGfx", "forwardPlusEnable", "").empty() &&
		cfg.get("SkyGfx", "vehEnvIntensity", "").empty() &&
		cfg.get("SkyGfx", "vehPBRLayers", "").empty() &&
		cfg.get("SkyGfx", "waterParallaxEnable", "").empty() &&
		cfg.get("SkyGfx", "legacyCompat", "").empty();
	bool legacyIni = iniExisted && (legacyFlag || (!legacyFlagOff && legacyMarkersAbsent));
	c->legacyCompat = legacyIni ? 1 : 0;

	// Hotkeys: only overwrite when the INI actually carries them — named
	// configs (Save as New Config) don't write keySwitch/keyReload, so
	// missing keys must keep current bindings instead of resetting to 0x0.
	{
		std::string kval = cfg.get("SkyGfx", "keySwitch", "");
		if(!kval.empty())
			c->keys[0] = readhex(kval.c_str());
		kval = cfg.get("SkyGfx", "keyReload", "");
		if(!kval.empty())
			c->keys[1] = readhex(kval.c_str());
	}

	// [General] NoiseQuality (global utility noise texture): 0=32, 1=128,
	// 2=512, >=3=1024, default 0. Applied in refreshIni() -> the guarded
	// GenerateUtilityTexture call (regen only on actual resolution change).
	g_noiseQuality = readint(cfg.get("General", "NoiseQuality", ""), 0);

	// ===== Unified Pipeline (read first, locks building/vehicle pipes) =====
	// PBR = unified PBR for all assets, PS2/Xbox/Mobile/GTAIV = locked presets
	static StrAssoc pipelineMap[] = {
		{"PBR",    PIPELINE_PBR},
		{"Modern", PIPELINE_PBR},  // alias
		{"PS2",    PIPELINE_PS2},
		{"Xbox",   PIPELINE_XBOX},
		{"Mobile", PIPELINE_MOBILE},
		{"GTAIV",  PIPELINE_GTAIV},
		{"GTA5",   PIPELINE_GTA5},
		{"GTAV",   PIPELINE_GTA5},  // alias
		{"",       PIPELINE_PBR},  // default to PBR
	};
	c->pipeline = legacyIni ? -1 : StrAssoc::get(pipelineMap, pipelineRaw.c_str());

	// Pipeline override: force a specific pipeline for debugging (-1=disabled, 0=PBR, 1=PS2, 2=Xbox, 3=Mobile, 4=GTAIV)
	c->pipelineOverride = readint(cfg.get("SkyGfx", "pipelineOverride", ""), -1);
	c->pipelineOverride = -1;	// purged debug A/B force baked OFF (INI slimming)
	bool pipeOverrideActive = (c->pipelineOverride >= 0 && c->pipelineOverride <= 4);
	if(pipeOverrideActive)
		c->pipeline = c->pipelineOverride;

	// GTA V dedicated mode flag (RAGE-9): the `pipeline` key enables it via
	// the map above; the dedicated `gta5Mode` key (0/1) can promote any
	// pipeline to GTA5 or turn the mode off. Parsed BEFORE the pipe mapping so
	// a GTA5 selection maps its base pipes exactly like the other locked
	// presets. pipelineOverride is a debug force and keeps ownership while
	// active (its documented range 0-4 cannot select GTA5).
	if(pipeOverrideActive){
		c->gta5Mode = 0;
	}else{
		int gta5Raw = readint(cfg.get("SkyGfx", "gta5Mode", ""),
			(c->pipeline == PIPELINE_GTA5) ? 1 : 0);
		c->gta5Mode = gta5Raw ? 1 : 0;
		if(c->gta5Mode)
			c->pipeline = PIPELINE_GTA5;
		else if(c->pipeline == PIPELINE_GTA5)
			c->pipeline = PIPELINE_PBR;	// explicit gta5Mode=0 wins over pipeline=GTA5
	}

	// Map pipeline to internal building/vehicle pipes (locked presets).
	if(c->pipeline >= 0)
	switch(c->pipeline){
	case PIPELINE_PBR:
		c->buildingPipe = BUILDING_PBR;
		c->vehiclePipe = CAR_MODERN;
		c->colorFilter = COLORFILTER_MODERN;
		break;
	case PIPELINE_PS2:
		c->buildingPipe = BUILDING_PS2;
		c->vehiclePipe = CAR_PS2;
		break;
	case PIPELINE_XBOX:
		c->buildingPipe = BUILDING_XBOX;
		c->vehiclePipe = CAR_XBOX;
		break;
	case PIPELINE_MOBILE:
		c->buildingPipe = BUILDING_XBOX;  // Mobile uses Xbox building pipe
		c->vehiclePipe = CAR_MOBILE;
		break;
	case PIPELINE_GTAIV:
		// Locked IV preset: same shape as PBR -> Modern (pipes + colour filter).
		c->buildingPipe = BUILDING_GTAIV;
		c->vehiclePipe = CAR_GTAIV;
		c->colorFilter = COLORFILTER_GTAIV;
		break;
	case PIPELINE_GTA5:
		// RAGE-9: dedicated GTA V mode. The stub only owns the flag; the
		// renderer rides the PBR base pipes until the RAGE-3/4/5/7 lanes
		// bind the concrete GTA V shaders.
		GTA5_ApplyPipeline(c);
		c->buildingPipe = BUILDING_PBR;
		c->vehiclePipe = CAR_MODERN;
		c->colorFilter = COLORFILTER_MODERN;
		break;
	default:
		c->buildingPipe = BUILDING_PBR;
		c->vehiclePipe = CAR_MODERN;
		break;
	}

	// ===== Quality Preset (read second, sets feature defaults) =====
	// 0=LOW (PS2 classic), 1=MEDIUM (PC classic), 2=HIGH (Enhanced), 3=ULTRA (Full PBR)
	int preset = readint(cfg.get("SkyGfx", "qualityPreset", ""), legacyIni ? -1 : 3);  // default to ULTRA (vanilla INI: none)

	// CLASS 1 FIX: After preset block, unconditional reads use c->field as default
	// so absent keys preserve the preset value instead of clobbering with hardcoded default.

	// Apply preset defaults — individual INI values override these
	switch(preset){
	case 0: // LOW - PS2 classic
		// pipelineOverride locks building/vehicle pipes (mapped above): the
		// preset may only pick pipes when no override is active (case 3 never
		// sets pipes at all). colorFilter is re-read from the INI below.
		if(c->pipelineOverride < 0){
			c->buildingPipe = BUILDING_PS2;
			c->vehiclePipe = CAR_PS2;
		}
		c->colorFilter = COLORFILTER_PS2;
		c->smaaEnable = 0;
		c->ssaoEnable = 0;
		c->motionBlurEnable = 0;
		c->sssPostProcessEnable = 0;
		c->skinEnhanceEnable = 0;
		c->hairEnhanceEnable = 0;
		c->vegetationEnhanceEnable = 0;
		c->detailMaps = 0;
		c->stochastic = 0;
		c->dualPassBuilding = 0;
		c->dualPassVehicle = 0;
		c->dualPassGrass = 0;
		c->doglare = 0;
		c->neoWaterDrops = 0;
		c->ivDesaturation = 0.0f;
		c->ivGamma = 1.0f;
		c->ivVignetteIntensity = 0.0f;
		c->ivBloomIntensity = 0.0f;
		c->envMapSize = 128;
		c->envMapFarClipMult = 1.0f;
		break;
	case 1: // MEDIUM - PC classic
		if(c->pipelineOverride < 0){
			c->buildingPipe = BUILDING_XBOX;
			c->vehiclePipe = CAR_PC;
		}
		c->colorFilter = COLORFILTER_PC;
		c->smaaEnable = 1;
		c->ssaoEnable = 0;
		c->motionBlurEnable = 0;
		c->sssPostProcessEnable = 0;
		c->skinEnhanceEnable = 0;
		c->hairEnhanceEnable = 0;
		c->vegetationEnhanceEnable = 0;
		c->detailMaps = 1;
		c->stochastic = 0;
		c->dualPassBuilding = 1;
		c->dualPassVehicle = 1;
		c->doglare = 1;
		c->neoWaterDrops = 0;
		c->ivDesaturation = 0.0f;
		c->ivGamma = 1.0f;
		c->ivVignetteIntensity = 0.0f;
		c->ivBloomIntensity = 0.0f;
		c->envMapSize = 256;
		c->envMapFarClipMult = 1.0f;
		break;
	case 2: // HIGH - Enhanced
		if(c->pipelineOverride < 0){
			c->buildingPipe = BUILDING_XBOX;
			c->vehiclePipe = CAR_MODERN;
		}
		c->colorFilter = COLORFILTER_VCS;
		c->smaaEnable = 1;
		c->ssaoEnable = 1;
		c->ssaoRadius = 0.8f;
		c->ssaoPower = 1.5f;
		c->motionBlurEnable = 1;  // HIGH preset intentionally enables MB (with tuned strength); fresh-install INI defaults OFF
		c->motionBlurStrength = 0.3f;
		c->sssPostProcessEnable = 1;
		c->sssPostProcessStrength = 0.15f;
		c->skinEnhanceEnable = 1;
		c->hairEnhanceEnable = 1;
		c->vegetationEnhanceEnable = 1;
		c->detailMaps = 1;
		c->stochastic = 1;
		c->dualPassBuilding = 1;
		c->dualPassVehicle = 1;
		c->dualPassGrass = 1;
		c->doglare = 1;
		c->neoWaterDrops = 1;
		c->ivDesaturation = 0.2f;
		c->ivGamma = 1.0f;
		c->ivVignetteIntensity = 0.3f;
		c->ivVignetteRadius = 0.6f;
		c->ivVignetteContrast = 2.0f;
		c->ivBloomIntensity = 0.1f;
		c->ivExposure = 1.0f;
		c->envMapSize = 256;
		c->envMapFarClipMult = 1.5f;
		c->rgb1Mult = 0.9f;
		c->rgb2Mult = 0.9f;
		break;
	case 3: // ULTRA - Full PBR (settings from INI override below)
		// NOTE: buildingPipe and vehiclePipe are set by the pipeline switch above
		// Do NOT override them here — qualityPreset only sets features, not pipes
		c->colorFilter = COLORFILTER_VCS;
		c->smaaEnable = 1;
		c->ssaoEnable = 1;
		c->ssaoRadius = 1.0f;
		c->ssaoPower = 2.0f;
		c->ssaoKernelSize = 16;
		c->ssaoSampleCount = 16;
		c->motionBlurEnable = 1;  // ULTRA preset intentionally enables MB (full param set below); fresh-install INI defaults OFF
		c->motionBlurStrength = 0.4f;
		c->motionBlurRadial = 0.2f;
		c->motionBlurSpeedFactor = 0.3f;
		c->motionBlurCameraAware = 1;
		c->sssPostProcessEnable = 1;
		c->sssPostProcessStrength = 0.2f;
		c->sssPostProcessRadius = 3.0f;
		c->skinEnhanceEnable = 1;
		c->skinWrapFactor = 0.4f;
		c->skinSpecularPower = 24.0f;
		c->skinSpecularStrength = 0.2f;
		c->skinSSSStrength = 0.3f;
		c->hairEnhanceEnable = 1;
		c->hairAnisotropicPower = 48.0f;
		c->hairAnisotropicStrength = 0.4f;
		c->hairSSSStrength = 0.15f;
		c->vegetationEnhanceEnable = 1;
		c->vegetationSSSStrength = 0.2f;
		c->vegetationAmbientBoost = 1.3f;
		c->detailMaps = 1;
		c->stochastic = 1;
		c->dualPassBuilding = 1;
		c->dualPassVehicle = 1;
		c->dualPassGrass = 1;
		c->dualPassDefault = 1;
		c->dualPassPed = 1;
		c->doglare = 1;
		c->neoWaterDrops = 1;
		c->ivDesaturation = 0.15f; // was 1.0 = 50% grey wash under IVGrade saturate(desat*0.5)
		c->ivGamma = 1.0f;
		c->ivSaturation = 0.3f;
		c->ivCurves = 1.0f;
		c->ivVignetteIntensity = 0.15f;
		c->ivVignetteRadius = 0.70f;
		c->ivVignetteContrast = 1.5f;
		c->ivBloomIntensity = 0.05f;
		c->ivExposure = 2.5f;
		c->envMapSize = 512;
		c->envMapFarClipMult = 2.0f;
		c->envShininessMult = 1.0f;
		c->envSpecularityMult = 1.0f;
		c->envPower = 128.0f;
		// HIGH-2: was 0.95 — clampEnvSliderRanges pins envFresnel to [0..0.4]
		// (deliberate ceiling, see the read-site comment), so the preset writer
		// only ever produced an immediate clamp. Match the ceiling.
		c->envFresnel = 0.4f;
		c->rgb1Mult = 0.88f;
		c->rgb2Mult = 0.92f;
		break;
	}

	// Mirror the resolved preset into the live Config field (the Forward+
	// tier gate in pipeline_state.cpp SkygfxQualityTier reads it instead of
	// re-reading the INI). The seeding switch above is unchanged.
	c->qualityPresetLive = preset;

	// ===== Game preset (Style combo, `gamePreset` INI key) =====
	// PRESET OWNERSHIP CONTRACT (revised — user report: "settings are set to
	// don't change"): when `gamePreset` names a real preset (not CUSTOM/-1,
	// i.e. in [0,NUM_PRESETS)), the preset's table columns SEED the load.
	// An ABSENT preset-owned key keeps the preset value (the read is skipped,
	// no receipt). An EXPLICIT per-key INI value on a modern INI now WINS
	// over the preset ([PresetOverride] receipt, once per preset+key): the
	// preset supplies defaults, explicit skygfx.ini / menu-saved values layer
	// on top, so hand edits and reloads actually apply. A legacy INI (predates
	// gamePreset) keeps the old ignore behaviour ([PresetOwn] receipt) so its
	// stale buildingPipe=PBR/vehiclePipe=Modern/ivGradeEnable=0/ivMode=0 keys
	// can never resurrect an old look over the implicit default preset. Keys
	// that are NOT preset columns (envPower, ssaoRadius, ...) still override
	// exactly as before. saveConfigTo() persists gamePreset=CUSTOM via
	// PresetDivergentField() as soon as an applied value moved off the
	// preset, so a divergent file self-resolves to CUSTOM on the next save.
	// This is mod-side config only: GTA SA's own display/options/settings are
	// never read or written here.
	// DEFAULT: absent `gamePreset` key (fresh/missing) resolves to the maxed
	// modern preset (Maximum/Default) so load is maxed-out by default.
	// Explicit `gamePreset=-1` (CUSTOM) is preserved (key present) and keeps
	// the legacy behaviour: no preset apply here, every explicit key wins.
	// saveConfigTo() writes gamePreset=CUSTOM whenever a live edit diverges
	// from the preset row, so UI/hand edits always persist.
	std::string gamePresetRaw = cfg.get("SkyGfx", "gamePreset", "");
	int gamePreset = PRESET_CUSTOM;
	bool gamePresetKeyPresent = !gamePresetRaw.empty();
	if(gamePresetKeyPresent){
		gamePreset = readint(gamePresetRaw, PRESET_CUSTOM);
	}else{
		// Fresh/absent gamePreset: default to maxed-out modern preset.
		// Explicit gamePreset=-1 (CUSTOM) is preserved by the present-key branch.
		gamePreset = PRESET_SKYGFXPLUSULTRAMAXDELUXE;
		if(dbglog_first("preset_default_max"))
			dbglog("[Preset] default max preset applied name=%s idx=%d (gamePreset key absent)",
				presetNames[gamePreset], gamePreset);
	}
	bool presetOwned = gamePreset >= 0 && gamePreset < NUM_PRESETS;
	if(presetOwned)
		ApplyPreset(c, gamePreset);
	else
		c->preset = PRESET_CUSTOM;

	// Bounded receipt for a preset-owned key (once per preset+key).
	// When !presetOwned it returns false without reading (the real read runs).
	// ownedColumn=false for the sentinel-gated columns (-1 = leave the live
	// value unchanged): those are NOT preset-owned for this row, so an
	// explicit key still applies for that preset exactly as before.
	//
	// Return contract (see PRESET OWNERSHIP CONTRACT above):
	//   true  -> skip the read below; the preset-seeded value stands
	//            (absent key, or an explicit key in a LEGACY INI);
	//   false -> run the read; an explicit MODERN-INI value wins.
	auto skipPresetOwned = [&](const char *key, bool ownedColumn = true) -> bool {
		if(!presetOwned || !ownedColumn)
			return false;
		std::string raw = cfg.get("SkyGfx", key, "");
		if(raw.empty())
			return true;	// no explicit value: the preset value stands (no receipt)
		char tag[96];
		if(legacyIni){
			snprintf(tag, sizeof(tag), "presetown_%d_%s", gamePreset, key);
			if(dbglog_first(tag))
				dbglog("[PresetOwn] key=%s raw=%s ignored: gamePreset=%s(%d) owns it (legacy INI)",
					key, raw.c_str(), presetNames[gamePreset], gamePreset);
			return true;
		}
		snprintf(tag, sizeof(tag), "presetovr_%d_%s", gamePreset, key);
		if(dbglog_first(tag))
			dbglog("[PresetOverride] key=%s raw=%s applied over gamePreset=%s(%d) (explicit INI wins; next save records CUSTOM)",
				key, raw.c_str(), presetNames[gamePreset], gamePreset);
		return false;	// explicit modern-INI value: the read below applies it
	};

	// Snapshot the preset-seeded config for the [IniOverride] receipt: every
	// explicit key read below reports once when the INI value differs from
	// this seed (diagnostic only; see the helper above readIniFile).
	Config presetSeed = *c;

	// Written to `c` (the slot being loaded), NOT the global `config` pointer:
	// readInis()/reloadAllInis() load every numbered INI into configs[i-1] while
	// `config` still points at the active slot, so a write through `config`
	// clobbered the active slot and left the loaded slot's globals stale.
	if(!skipPresetOwned("ps2Modulate"))
		c->ps2ModulateGlobal = readint(cfg.get("SkyGfx", "ps2Modulate", ""), 0);
	if(!skipPresetOwned("dualPass"))
		c->dualPassGlobal = readint(cfg.get("SkyGfx", "dualPass", ""), 0);

	// Explicit buildingPipe/vehiclePipe INI values override pipeline mapping
	static StrAssoc buildingPipeMap[] = {
		{"PS2",    BUILDING_PS2},
		{"PC",     BUILDING_XBOX},
		{"Xbox",   BUILDING_XBOX},
		{"GTAIV",  BUILDING_GTAIV},
		{"PBR",    BUILDING_PBR},
		{"",       -1},
	};
	int bpOverride = StrAssoc::get(buildingPipeMap, cfg.get("SkyGfx", "buildingPipe", "").c_str());
	if(skipPresetOwned("buildingPipe")){
		/* preset owns buildingPipe (see PRESET OWNERSHIP CONTRACT) */
	}else if(bpOverride >= 0)
		c->buildingPipe = bpOverride;
	else if(legacyIni)
		c->buildingPipe = 0;	// vanilla INI default; iCanHas* is a capability gate, never set from INI

	static StrAssoc vehiclePipeMap[] = {
		{"PS2",     CAR_PS2},
		{"PC",      CAR_PC},
		{"Xbox",    CAR_XBOX},
		{"Specular", CAR_SPEC},
		{"Mobile",  CAR_MOBILE},
		{"Neo",     CAR_NEO},
		{"Leeds",   CAR_LCS},
		{"LCS",     CAR_LCS},
		{"VCS",     CAR_VCS},
		{"Env",     CAR_ENV},
		{"GTAIV",   CAR_GTAIV},
		{"Modern",  CAR_MODERN},
		{"",        -1},
	};
	int vpOverride = StrAssoc::get(vehiclePipeMap, cfg.get("SkyGfx", "vehiclePipe", "").c_str());
	if(skipPresetOwned("vehiclePipe")){
		/* preset owns vehiclePipe (see PRESET OWNERSHIP CONTRACT) */
	}else if(vpOverride >= 0)
		c->vehiclePipe = vpOverride;
	else if(legacyIni)
		c->vehiclePipe = 0;	// vanilla INI default; iCanHas* is a capability gate, never set from INI

	// Pipe-conjunction #4: INI buildingPipe/vehiclePipe overrides (and the
	// qualityPreset case pipes above) diverge from the `pipeline` key's
	// locked combo — re-derive config->pipeline NOW so the PBR colour-filter
	// force below and the IV grade family default further down key on the
	// ACTUAL pipes/filter, not the stale INI pipeline.
	derivePipelineFromPipes(c);

	if(!skipPresetOwned("detailMaps", presetOwned && presetConfigs[gamePreset].detailMaps >= 0))
		c->detailMaps = readint(cfg.get("SkyGfx", "detailMaps", ""), c->detailMaps);	// building pipe only
	if(!skipPresetOwned("stochasticTexturing", presetOwned && presetConfigs[gamePreset].stochastic >= 0))
		c->stochastic = readint(cfg.get("SkyGfx", "stochasticTexturing", ""), c->stochastic);

	if(!skipPresetOwned("ps2ModulateBuilding"))
		c->ps2ModulateBuilding = readint(cfg.get("SkyGfx", "ps2ModulateBuilding", ""), c->ps2ModulateGlobal);	// building pipe only
	if(!skipPresetOwned("dualPassBuilding"))
		c->dualPassBuilding = readint(cfg.get("SkyGfx", "dualPassBuilding", ""), c->dualPassGlobal);	// building pipe only

	// PBR building env/reflection — ported from the GTA IV building path; see
	// skygfx.h and the env block at the end of main_building(). 0/0.0 = legacy
	// PBR (no reflection at all for env-mapped materials). Missing keys keep
	// the guarded defaults (1 / 0.15); out-of-range values are clamped so a
	// hand-edited INI cannot push a bad mask/strength into the shader.
	c->bldEnvReflect = readint(cfg.get("SkyGfx", "bldEnvReflect", ""), 1);	// building pipe only
	c->bldEnvReflect = clampInt(c->bldEnvReflect, 0, 1);
	c->bldSkyReflect = readfloat(cfg.get("SkyGfx", "bldSkyReflect", ""), 0.15f);	// building pipe only
	c->bldSkyReflect = clampFloat(c->bldSkyReflect, 0.0f, 1.0f);

	// Rounded hard-edge normals (PBR building PS c112.x). 0 = off (identity),
	// strength 0..4 clamped so a hand-edited INI cannot over-drive the blend.
	c->edgeSmoothEnable = readint(cfg.get("SkyGfx", "edgeSmooth", ""), 0);	// building pipe only
	if(c->edgeSmoothEnable) c->edgeSmoothEnable = 1;
	c->edgeSmoothStrength = readfloat(cfg.get("SkyGfx", "edgeSmoothStrength", ""), 1.0f);
	c->edgeSmoothStrength = clampFloat(c->edgeSmoothStrength, 0.0f, 4.0f);

	if(!skipPresetOwned("dualPassVehicle"))
		c->dualPassVehicle = readint(cfg.get("SkyGfx", "dualPassVehicle", ""), c->dualPassGlobal);	// vehicle pipe only
	c->leedsShininessMult = readfloat(cfg.get("SkyGfx", "leedsShininessMult", ""), 1.0);	// vehicle pipe only
	c->neoShininessMult = readfloat(cfg.get("SkyGfx", "neoShininessMult", ""), 1.0);	// vehicle pipe only
	c->neoSpecularityMult = readfloat(cfg.get("SkyGfx", "neoSpecularityMult", ""), 1.0);	// vehicle pipe only
	c->envShininessMult = readfloat(cfg.get("SkyGfx", "envShininessMult", ""), 1.0);	// vehicle pipe only
	c->envSpecularityMult = readfloat(cfg.get("SkyGfx", "envSpecularityMult", ""), 1.0);	// vehicle pipe only
	c->envPower = readfloat(cfg.get("SkyGfx", "envPower", ""), 20.0);	// vehicle pipe only
	// envPower is a specular exponent: the default is ~20 and the ULTRA preset
	// uses 128. A hand-edited 380.36 (user report) collapses the highlight to a
	// pinprick / NaN-prone pow. Clamp to a sane [1..128] with a one-time note.
	if(!legacyIni && (c->envPower < 1.0f || c->envPower > 128.0f)){
		static bool s_envPowerWarned = false;
		if(!s_envPowerWarned){
			s_envPowerWarned = true;
			dbglog("[Config] envPower=%.2f outside [1..128], clamping", c->envPower);
		}
		c->envPower = (c->envPower < 1.0f) ? 1.0f : 128.0f;
	}
	iniOverrideF(cfg, "SkyGfx", "envPower", presetSeed.envPower, c->envPower);
	// HIGH-2: was 0.7 — the [0..0.4] ceiling in clampEnvSliderRanges (called
	// 7 lines below; comment: "Menu sliders ... 0.0-0.4 (user request)") is
	// deliberate, so align the absent-key default with it.
	c->envFresnel = readfloat(cfg.get("SkyGfx", "envFresnel", ""), legacyIni ? 0.7f : 0.4f);	// vehicle pipe only
	// PBR vehicle layer bitmask (bit0=base,1=env,2=spec,3=rim,4=ibl,5=sky,6=clearcoat,7=normbuf)
	c->vehPBRLayers = readint(cfg.get("SkyGfx", "vehPBRLayers", ""), 255);	// vehicle pipe only
	// 8 defined layer bits (bit0..bit7) — same range as the menu row (0..255).
	c->vehPBRLayers = clampInt(c->vehPBRLayers, 0, 255);
	// vehEnvIntensity: ONE source of truth for the default = 0.4. The physical
	// range is [0..0.4] (menu slider + reset default 0.4, debugmenu_ui.cpp:4088;
	// useful values as low as 0.02) and clampEnvSliderRanges pins it on load,
	// reload and save. The old non-legacy 1.0 default was unreachable: every
	// load clamped it to 0.4 with a log line. Now legacy-identical.
	c->vehEnvIntensity = readfloat(cfg.get("SkyGfx", "vehEnvIntensity", ""), 0.4f);	// vehicle pipe only
	// Menu sliders for these two are 0.0-0.4 (user request). Shared helper also
	// re-asserted in refreshIni() and saveConfigTo() so no load/save/runtime
	// path can exceed the range (safety net for hand-edited INIs).
	clampEnvSliderRanges(c);
	c->vehChromeEnvThreshold = readfloat(cfg.get("SkyGfx", "vehChromeEnvThreshold", ""), 0.0f);	// vehicle pipe only
	// Chrome breakdown (Part B/C) — literal defaults (self-fallback NOT used
	// here; keep in sync with skygfx.h comments and the Car Chrome BRDF row).
	c->vehAutoChrome = readint(cfg.get("SkyGfx", "vehAutoChrome", ""), 1);	// vehicle pipe only
	c->chromeF0 = readfloat(cfg.get("SkyGfx", "chromeF0", ""), 0.56f);	// vehicle pipe only
	c->chromeGloss = readfloat(cfg.get("SkyGfx", "chromeGloss", ""), 0.90f);	// vehicle pipe only
	c->chromeMetallic = readfloat(cfg.get("SkyGfx", "chromeMetallic", ""), 1.0f);	// vehicle pipe only
	c->chromeEnvBoost = readfloat(cfg.get("SkyGfx", "chromeEnvBoost", ""), 1.0f);	// vehicle pipe only
	c->chromeClearcoat = readfloat(cfg.get("SkyGfx", "chromeClearcoat", ""), 0.6f);	// vehicle pipe only
	clampChromeParams(c);
	// [IniOverride] receipt (post-clamp effective value).
	iniOverrideF(cfg, "SkyGfx", "chromeF0", presetSeed.chromeF0, c->chromeF0);
	// R6 vehicle reflection model: a quality/style preset plus a hidden
	// per-field override mask (state owned by vehiclePipe.cpp). The env/chrome
	// keys above are the override VALUES; the mask pins individual fields on
	// top of the preset. Mode values: 0=Off 1=Specular 2=Balanced 3=Full.
	// Numeric spellings accepted, "" = Full (shipped defaults).
	static StrAssoc reflectionModeMap[] = {
		{"Off",      0}, {"Specular", 1}, {"Balanced", 2}, {"Full",     3},
		{"0",        0}, {"1",        1}, {"2",        2}, {"3",        3},
		{"",         3},
	};
	vehiclePipe_setReflectionMode(StrAssoc::get(reflectionModeMap,
		cfg.get("SkyGfx", "reflectionMode", "").c_str()));	// vehicle pipe only
	vehiclePipe_setReflectionOverrideMask(
		(uint32_t)readhex(cfg.get("SkyGfx", "reflectionOverrides", "").c_str()));	// vehicle pipe only (hidden)
	// RE5 R1 option A (docs/reports/re5-r1-decision.md §4): fresh/missing-key
	// modern INI defaults tonemapAutoExposure to 0, so a fresh install can
	// never silently run the (now fixed, but unvalidated) frame-adaptive path
	// by accident. Explicit INI value always wins; the shipped live INI has
	// tonemapAutoExposure=0, so this default changes nothing on disk.
	c->tonemapAutoExposure = readint(cfg.get("SkyGfx", "tonemapAutoExposure", ""), 0);
	c->tonemapAdaptSpeed = readfloat(cfg.get("SkyGfx", "tonemapAdaptSpeed", ""), 0.12f);
	c->tonemapKeyStrength = readfloat(cfg.get("SkyGfx", "tonemapKeyStrength", ""), 1.0f);
	c->tonemapMinExposure = readfloat(cfg.get("SkyGfx", "tonemapMinExposure", ""), 0.5f);
	// HIGH-1: was 2.0 — contradicted the clampTonemapExposureRanges ceiling of
	// 1.0 (every load immediately re-pinned it, so the default was a lie).
	c->tonemapMaxExposure = readfloat(cfg.get("SkyGfx", "tonemapMaxExposure", ""), 1.0f);
	// User pivot curve (TonemapPass c8) — identity defaults 0/0/0.5
	c->tonemapCurveLows = readfloat(cfg.get("SkyGfx", "tonemapCurveLows", ""), 0.0f);
	c->tonemapCurveHighs = readfloat(cfg.get("SkyGfx", "tonemapCurveHighs", ""), 0.0f);
	c->tonemapCurveMid = readfloat(cfg.get("SkyGfx", "tonemapCurveMid", ""), 0.5f);
	// Exposure ranges Min [-0.5..0.5] / Max [-0.5..1.0] + Min<=Max + curve
	// bounds — clamped here + refreshIni() + saveConfigTo() (env-clamp pattern).
	clampTonemapExposureRanges(c);
	if(!skipPresetOwned("envMapSize", presetOwned && presetConfigs[gamePreset].envMapSize >= 0)){
		c->envMapSize = readint(cfg.get("SkyGfx", "envMapSize", ""), legacyIni ? 256 : c->envMapSize);	// vehicle pipe only
		// Clamp before rounding up: values >= 2^30 hang boot in the loop below and
		// the multiply overflows. 4096 is far above any sane env map size.
		c->envMapSize = clampInt(c->envMapSize, 1, 4096);
		int i = 1;
		while(i < c->envMapSize && i > 0 && i < 0x40000000) i *= 2;
		c->envMapSize = i;
	}
	if(!skipPresetOwned("envMapFarClipMult", presetOwned && presetConfigs[gamePreset].envMapFarClipMult >= 0.0f))
		c->envMapFarClipMult = readfloat(cfg.get("SkyGfx", "envMapFarClipMult", ""), legacyIni ? 1.0f : c->envMapFarClipMult);	// vehicle pipe only
	// envMapUseLODs — purged dead key (inert since the envmap LOD capture
	// rework, envmap.cpp:1186-1191): read-to-track, value discarded.
	cfg.get("SkyGfx", "envMapUseLODs", "");

	// Normal mapping
	// KNOWN REGRESSION CLASS (recorded 2026-12-18): with normal maps and the
	// other experimental postfx toggles (pipeChainEnable, dofEnable,
	// sunShaftsEnable, radiosity) enabled in skygfx.ini, the game correlated
	// with ~7.7 fps vs ~23.8 fps on the known-good config, plus a blank screen
	// at launch and corrupted meshes around CJ's house. normalMapEnable is a
	// documented 0x7ECABB crash/mesh-corruption class, which is why the
	// default is 0. We have NOT root-caused the code path yet: the mitigation
	// was restoring skygfx.ini from the known-good backup (regressed copy kept
	// as skygfx.ini.bak_before_restore_20261218). If this returns, bisect
	// these toggles first before touching render code.
	// NOTE: the postfx keys are LIVE: dofEnable/dof* and sunShaftsEnable/
	// sunShafts* have Config fields (skygfx.h), are read in readIniFile below,
	// and are consumed by DrawDOF / DrawSunShafts; bloom* by DrawBloom and
	// godRays* by DrawGodRays (all in postfx.cpp). Setting them does take
	// effect - the regression above is a separate, unroot-caused issue.
	c->normalMapEnable = readint(cfg.get("SkyGfx", "normalMapEnable", ""), 0);
	// normalMapIntensity / normalMapPlayerOnly — purged dead keys (menu-only,
	// 0 render consumers; normalMapEnable is the live toggle): read-to-track.
	cfg.get("SkyGfx", "normalMapIntensity", "");
	cfg.get("SkyGfx", "normalMapPlayerOnly", "");

	if(!skipPresetOwned("sunGlare", presetOwned && presetConfigs[gamePreset].doglare >= 0)){
		c->doglare = readint(cfg.get("SkyGfx", "sunGlare", ""), -1);
		if(c->doglare < 0){
			iCanHasSunGlare = false;
			c->doglare = 0;
		}
	}

	if(!skipPresetOwned("ps2ModulateGrass"))
		c->ps2ModulateGrass = readint(cfg.get("SkyGfx", "ps2ModulateGrass", ""), c->ps2ModulateGlobal);
	if(!skipPresetOwned("dualPassGrass"))
		c->dualPassGrass = readint(cfg.get("SkyGfx", "dualPassGrass", ""), c->dualPassGlobal);
	c->grassAddAmbient = readint(cfg.get("SkyGfx", "grassAddAmbient", ""), 0);
//	ps2grassFiles = readint(cfg.get("SkyGfx", "ps2grassFiles", ""), 0);
	c->fixGrassPlacement = readint(cfg.get("SkyGfx", "grassFixPlacement", ""), 0);
	c->backfaceCull = readint(cfg.get("SkyGfx", "grassBackfaceCull", ""), 1);

	static StrAssoc boolMap[] = {
		{"0",       0},
		{"false",   0},
		{"1",       1},
		{"true",    1},
		{"",       -1},
	};
	if(!skipPresetOwned("dualPassDefault"))
		c->dualPassDefault = readint(cfg.get("SkyGfx", "dualPassDefault", ""), c->dualPassGlobal);
	if(!skipPresetOwned("dualPassPed"))
		c->dualPassPed = readint(cfg.get("SkyGfx", "dualPassPed", ""), c->dualPassGlobal);	// ped pipe only
	// pedShadows/stencilShadows are -1 (leave game default) / 0 / 1 toggles.
	// boolMap only knows the keyword forms, so a numeric "2" used to fall
	// through to the -1 sentinel (silently ignored). Parse the numeric form
	// too and clamp to [-1..1] (2 -> 1) with a one-time note.
	auto parseShadowToggle = [&](const char *key, const char *tag) -> int {
		std::string raw = cfg.get("SkyGfx", key, "");
		int v = StrAssoc::get(boolMap, raw.c_str());
		if(v < 0 && !raw.empty()){
			int n = readint(raw, -1);
			if(n >= 0){
				if(n > 1 || n < -1){
					static bool s_shadowWarned = false;
					if(!s_shadowWarned){
						s_shadowWarned = true;
						dbglog("[Config] %s=%d outside [-1..1], clamping", tag, n);
					}
					n = (n > 1) ? 1 : -1;
				}
				v = n;
			}
		}
		return v;
	};
	if(!skipPresetOwned("pedShadows"))
		c->pedShadows = parseShadowToggle("pedShadows", "pedShadows");
	if(!skipPresetOwned("stencilShadows"))
		c->stencilShadows = parseShadowToggle("stencilShadows", "stencilShadows");
	disableClouds = readint(cfg.get("SkyGfx", "disableClouds", ""), 0);
	// cloudsEnable — THE one cloud-system switch (2026-12-31, cloud-system.md
	// §Fix-node removal): every render-state repair is baked into
	// CClouds__Render_hygiene unconditionally, so cloudsEnable=0 is the only
	// off (vanilla inherited states + minimal leak repair).
	c->cloudsEnable = readint(cfg.get("SkyGfx", "cloudsEnable", ""), 1) != 0;
	disableGamma = readint(cfg.get("SkyGfx", "disableGamma", ""), 0);
	disableGamma = false;	// purged fix key baked OFF (shipped default, INI slimming)
	transparentLockon = readint(cfg.get("SkyGfx", "transparentLockon", ""), 0);
	fixShadows = readint(cfg.get("SkyGfx", "fixShadows", ""), 0);
	fixShadows = 0;	// purged fix key baked OFF (shipped default, INI slimming)
	// Shadow-fix split: -1 follows fixShadows, 0/1 are explicit, 2 selects the
	// dynamic slope-scaled decal bias. Missing keys keep the pre-split behaviour.
	fixShadowDecalBias = readint(cfg.get("SkyGfx", "fixShadowDecalBias", ""), -1);
	if(fixShadowDecalBias < -1) fixShadowDecalBias = -1;
	if(fixShadowDecalBias > 2)  fixShadowDecalBias = 2;
	fixShadowDecalBias = -1;	// purged bias experiment baked to follow fixShadows (INI slimming)
	fixShadowNearPlane = readint(cfg.get("SkyGfx", "fixShadowNearPlane", ""), -1);
	if(fixShadowNearPlane < -1) fixShadowNearPlane = -1;
	if(fixShadowNearPlane > 1)  fixShadowNearPlane = 1;
	fixShadowNearPlane = -1;	// purged bias experiment baked to follow fixShadows (INI slimming)
	c->lightningIlluminatesWorld = readint(cfg.get("SkyGfx", "lightningIlluminatesWorld", ""), 0);	// building pipe only

	static StrAssoc colorFilterMap[] = {
		{"None",    COLORFILTER_NONE},
		{"PS2",     COLORFILTER_PS2},
		{"PC",      COLORFILTER_PC},
		{"Mobile",  COLORFILTER_MOBILE},
		{"III",     COLORFILTER_III},
		{"VC",      COLORFILTER_VC},
		{"VCS",     COLORFILTER_VCS},
		{"GTAIV",   COLORFILTER_GTAIV},
		{"Modern",  COLORFILTER_MODERN},
		{"",        COLORFILTER_PC},
	};
	static StrAssoc ps2pcMap[] = {
		{"PS2",     0},
		{"PC",      1},
		{"",        1},
	};
	if(!skipPresetOwned("colorFilter"))
		c->colorFilter = StrAssoc::get(colorFilterMap, cfg.get("SkyGfx", "colorFilter", "").c_str());
	// PBR pipeline always uses Modern color filter (Hable filmic tonemap
	// applied in PostFX) — MANDATORY, independent of colorFilterEnable. An
	// INI `colorFilter=None` + `colorFilterEnable=1` under PBR is a conflict:
	// warn once and override. derivePipelineFromPipes() re-asserts the same
	// force on every reload/setConfig.
	if(c->pipeline == PIPELINE_PBR && c->colorFilter != COLORFILTER_MODERN){
		static bool s_pbrCfWarned = false;
		if(!s_pbrCfWarned){
			s_pbrCfWarned = true;
			dbglog("[Config] pipeline=PBR requires colorFilter=Modern(8); overriding INI colorFilter=%d",
				c->colorFilter);
		}
		c->colorFilter = COLORFILTER_MODERN;
	}
	// GTA IV pipeline is the same locked shape: pipeline=GTAIV (mapped at
	// :1061-1066) and gamePreset=IV (preset row) both select COLORFILTER_GTAIV,
	// but the unconditional read above defaults an absent `colorFilter=` key
	// to COLORFILTER_PC(2). Re-force the IV filter exactly like the PBR lock —
	// precedence is identical too: an explicit INI `colorFilter=N` under
	// pipeline=GTAIV is overridden (warn once). The legacy [GTAIV]
	// ivColorFilter=0/1 alias block runs later and still wins (documented
	// alias precedence). derivePipelineFromPipes() intentionally does NOT
	// force this (so ivColorFilter=0 under bp=GTAIV is not reverted every
	// frame); refreshIni keeps the loaded value.
	if(c->pipeline == PIPELINE_GTAIV && c->colorFilter != COLORFILTER_GTAIV){
		static bool s_ivCfWarned = false;
		if(!s_ivCfWarned){
			s_ivCfWarned = true;
			dbglog("[Config] pipeline=GTAIV requires colorFilter=GTAIV(7); overriding INI colorFilter=%d",
				c->colorFilter);
		}
		c->colorFilter = COLORFILTER_GTAIV;
	}
	ps2pcMap[2].val = c->colorFilter == COLORFILTER_PS2 ? 0 : 1;
	c->rgb1Mult = readfloat(cfg.get("SkyGfx", "rgb1Mult", ""), 1.0f);
	c->rgb2Mult = readfloat(cfg.get("SkyGfx", "rgb2Mult", ""), 1.0f);
	if(!skipPresetOwned("infraredVision"))
		c->infraredVision = StrAssoc::get(ps2pcMap, cfg.get("SkyGfx", "infraredVision", "").c_str());
	if(!skipPresetOwned("nightVision"))
		c->nightVision = StrAssoc::get(ps2pcMap, cfg.get("SkyGfx", "nightVision", "").c_str());
	if(!skipPresetOwned("grainFilter"))
		c->grainFilter = StrAssoc::get(ps2pcMap, cfg.get("SkyGfx", "grainFilter", "").c_str());
	c->usePCTimecyc = readint(cfg.get("SkyGfx", "usePCTimecyc", ""), 0);

	tmpint = readint(cfg.get("SkyGfx", "blurLeft", ""), 4000);
	c->offLeft = tmpint == 4000 ? defaultColourLeftUOffset : tmpint;
	tmpint = readint(cfg.get("SkyGfx", "blurTop", ""), 4000);
	c->offTop = tmpint == 4000 ? defaultColourTopVOffset : tmpint;
	tmpint = readint(cfg.get("SkyGfx", "blurRight", ""), 4000);
	c->offRight = tmpint == 4000 ? defaultColourRightUOffset : tmpint;
	tmpint = readint(cfg.get("SkyGfx", "blurBottom", ""), 4000);
	c->offBottom = tmpint == 4000 ? defaultColourBottomVOffset : tmpint;

	if(!skipPresetOwned("doRadiosity")){
		tmpint = readint(cfg.get("SkyGfx", "doRadiosity", ""), 4000);
		c->doRadiosity = tmpint == 4000 ? original_bRadiosity : tmpint;	// saved value from stream.ini
	}

	static StrAssoc ps2shdrMap[] = {
		{"PS2",     0},
		{"Shader",  1},
		{"",        1},
	};
	if(!skipPresetOwned("radiosity"))
		c->radiosity = StrAssoc::get(ps2shdrMap, cfg.get("SkyGfx", "radiosity", "").c_str());

	if(!skipPresetOwned("vcsTrails"))
		c->vcsTrails = readint(cfg.get("SkyGfx", "vcsTrails", ""), 0);
	c->trailsLimit = readint(cfg.get("SkyGfx", "trailsLimit", ""), 80);
	c->trailsIntensity = readint(cfg.get("SkyGfx", "trailsIntensity", ""), 38);
	c->trailsResolution = readint(cfg.get("SkyGfx", "trailsResolution", ""), 1);

	c->radiosityFilterPasses = readint(cfg.get("SkyGfx", "radiosityFilterPasses", ""), 2);
	c->radiosityRenderPasses = readint(cfg.get("SkyGfx", "radiosityRenderPasses", ""), 1);
	c->radiosityIntensity = readint(cfg.get("SkyGfx", "radiosityIntensity", ""), 0x23);
	// resetValues() writes these straight into the game's CPostEffects globals
	// (0x8D510C/0x8D5110/0x8D5118): the pass counts drive the game's radiosity
	// loop, so a hand-edited INI must not carry a negative/huge value past the
	// menu ranges (passes 0..8, intensity 0..255 — menu_settings.cpp rows).
	if(c->radiosityFilterPasses < 0 || c->radiosityFilterPasses > 8){
		if(dbglog_throttle("radpass_clamp"))
			dbglog("radiosityFilterPasses=%d outside [0..8], clamping", c->radiosityFilterPasses);
		c->radiosityFilterPasses = (c->radiosityFilterPasses < 0) ? 0 : 8;
	}
	if(c->radiosityRenderPasses < 0 || c->radiosityRenderPasses > 8){
		if(dbglog_throttle("radpass_clamp"))
			dbglog("radiosityRenderPasses=%d outside [0..8], clamping", c->radiosityRenderPasses);
		c->radiosityRenderPasses = (c->radiosityRenderPasses < 0) ? 0 : 8;
	}
	if(c->radiosityIntensity < 0 || c->radiosityIntensity > 255){
		if(dbglog_throttle("radpass_clamp"))
			dbglog("radiosityIntensity=%d outside [0..255], clamping", c->radiosityIntensity);
		c->radiosityIntensity = (c->radiosityIntensity < 0) ? 0 : 255;
	}

	if(!skipPresetOwned("neoWaterDrops", presetOwned && presetConfigs[gamePreset].neoWaterDrops >= 0)){
		c->neoWaterDrops = readint(cfg.get("SkyGfx", "neoWaterDrops", ""), -1);
		if(c->neoWaterDrops < 0){
			iCanHasNeoDrops = false;
			c->neoWaterDrops = 0;
		}
	}
	c->neoBloodDrops = readint(cfg.get("SkyGfx", "neoBloodDrops", ""), 0);
	fixPcCarLight = readint(cfg.get("SkyGfx", "fixPcCarLight", ""), 0);
	fixPcCarLight = false;	// purged fix key baked OFF (shipped default, INI slimming)
	explicitBuildingPipe_tmp = readint(cfg.get("SkyGfx", "explicitBuildingPipe", ""), -1);
	explicitBuildingPipe_tmp = -1;	// purged debug force baked OFF (INI slimming)
	// tagsBuildingPipe follows the same pipeline as main building pipe
	if(skipPresetOwned("tagsBuildingPipe")){
		// preset owns buildingPipe, so the tag pipe follows it (a stale
		// tagsBuildingPipe=PBR in the INI must not diverge from an IV preset)
		c->tagsBuildingPipe = c->buildingPipe;
	}else{
		int tagBp = StrAssoc::get(buildingPipeMap, cfg.get("SkyGfx", "tagsBuildingPipe", "").c_str());
		c->tagsBuildingPipe = (tagBp >= 0) ? tagBp : c->buildingPipe;
	}

	c->zwriteThreshold = readint(cfg.get("SkyGfx", "zwriteThreshold", ""), 128);
	c->zwriteThreshold = clampInt(c->zwriteThreshold, 0, 255);

	c->zwriteThresholdGrass = readint(cfg.get("SkyGfx", "zwriteThresholdGrass", ""), 128);
	c->zwriteThresholdGrass = clampInt(c->zwriteThresholdGrass, 0, 255);

	c->zwriteThresholdPed = readint(cfg.get("SkyGfx", "zwriteThresholdPed", ""), 128);	// ped pipe only
	c->zwriteThresholdPed = clampInt(c->zwriteThresholdPed, 0, 255);

	c->coronaZtest = readint(cfg.get("SkyGfx", "coronaZtest", ""), -1);
	// resetValues() only handles -1/0/1; any other value (e.g. 2) silently
	// no-ops the corona z-test patch. Clamp to [-1..1] with a one-time note.
	if(c->coronaZtest < -1 || c->coronaZtest > 1){
		static bool s_coronaZtestWarned = false;
		if(!s_coronaZtestWarned){
			s_coronaZtestWarned = true;
			dbglog("[Config] coronaZtest=%d outside [-1..1], clamping", c->coronaZtest);
		}
		c->coronaZtest = (c->coronaZtest < -1) ? -1 : 1;
	}

	c->bYCbCrFilter = readint(cfg.get("SkyGfx", "YCbCrCorrection", ""), 0);
	c->lumaScale = readfloat(cfg.get("SkyGfx", "lumaScale", ""), 219.0f/255.0f);
	c->lumaOffset = readfloat(cfg.get("SkyGfx", "lumaOffset", ""), 16.0f/255.0f);
	c->cbScale = readfloat(cfg.get("SkyGfx", "CbScale", ""), 1.23f);
	c->cbOffset = readfloat(cfg.get("SkyGfx", "CbOffset", ""), 0.0f);
	c->crScale = readfloat(cfg.get("SkyGfx", "CrScale", ""), 1.23f);
	c->crOffset     = readfloat(cfg.get("SkyGfx", "CrOffset", ""), 0.0f);

	// SSAO
	if(!skipPresetOwned("ssaoEnable"))
		c->ssaoEnable = readint(cfg.get("SkyGfx", "ssaoEnable", ""), c->ssaoEnable);
	iniOverrideI(cfg, "SkyGfx", "ssaoEnable", presetSeed.ssaoEnable, c->ssaoEnable);
	c->ssaoRadius = readfloat(cfg.get("SkyGfx", "ssaoRadius", ""), c->ssaoRadius);
	c->ssaoPower = readfloat(cfg.get("SkyGfx", "ssaoPower", ""), c->ssaoPower);
	// ssaoKernelSize — purged dead key (no render consumer; the SSAO passes
	// read ssaoPower/ssaoRadius/ssaoSampleCount): read-to-track only.
	cfg.get("SkyGfx", "ssaoKernelSize", "");
	c->ssaoSampleCount = readint(cfg.get("SkyGfx", "ssaoSampleCount", ""), c->ssaoSampleCount);
	// Kernel/sample ranges match the legacy DebugMenu rows (1..64,
	// debugmenu_ui.cpp:323-324). The ImGui rows are read-only, so a
	// hand-edited INI is the remaining out-of-range writer.
	c->ssaoKernelSize = clampFloat(c->ssaoKernelSize, 1.0f, 64.0f);
	c->ssaoSampleCount = clampInt(c->ssaoSampleCount, 1, 64);
	// ssaoPower is a gamma on occlusion: 9.237 amplified mild AO into the
	// hard object-shaped silhouette (sane range [0.5..4.0], presets 1.5/2.0).
	clampSsaoPower(c);

	if(!skipPresetOwned("smaaEnable", presetOwned && presetConfigs[gamePreset].smaaEnable >= 0))
		c->smaaEnable = readint(cfg.get("SkyGfx", "smaaEnable", ""), c->smaaEnable);

	// Motion Blur
	c->motionBlurEnable = readint(cfg.get("SkyGfx", "motionBlurEnable", ""), legacyIni ? 0 : c->motionBlurEnable);
	c->motionBlurStrength = readfloat(cfg.get("SkyGfx", "motionBlurStrength", ""), c->motionBlurStrength);
	c->motionBlurRadial = readfloat(cfg.get("SkyGfx", "motionBlurRadial", ""), c->motionBlurRadial);
	c->motionBlurSpeedFactor = readfloat(cfg.get("SkyGfx", "motionBlurSpeedFactor", ""), c->motionBlurSpeedFactor);
	c->motionBlurCameraAware = readint(cfg.get("SkyGfx", "motionBlurCameraAware", ""), c->motionBlurCameraAware);

	// Velocity Buffer
	c->velocityBufferEnable = readint(cfg.get("SkyGfx", "velocityBufferEnable", ""), legacyIni ? 0 : 1);

	// Faux Normal Buffer (stereo disparity)
	c->normalBufferEnable = readint(cfg.get("SkyGfx", "normalBufferEnable", ""), legacyIni ? 0 : 1);
	// normalBufferOffset / normalBufferScale: retired (native-first normal
	// plan). The INI keys are still accepted but ignored - never delete user
	// INI keys.
	// c->normalBufferOffset = readfloat(cfg.get("SkyGfx", "normalBufferOffset", ""), 0.5f);
	// c->normalBufferScale = readfloat(cfg.get("SkyGfx", "normalBufferScale", ""), 1.0f);

	// 4-Pipe Chain
	c->pipeChainEnable = readint(cfg.get("SkyGfx", "pipeChainEnable", ""), 0);
	c->pipeChainIntensity = readfloat(cfg.get("SkyGfx", "pipeChainIntensity", ""), 0.3f); // was 0.5 — subtle/correct default
	iniOverrideF(cfg, "SkyGfx", "pipeChainIntensity", presetSeed.pipeChainIntensity, c->pipeChainIntensity);

	// Debug toggles — set to 0 to bypass effects for black screen isolation
	// colorFilterEnable also records USER INTENT (latch above): every legit
	// INI path (readIni / reloadAllInis / loadConfigFile) flows through here.
	// Absent-key default: preserve the preset-seeded value for the Vanilla
	// family (ApplyVanillaBaseline latches the bypass 0 via
	// cfEnableSetUserIntent) instead of clobbering it with the hardcoded 1;
	// every other config keeps the documented default 1. An explicit INI key
	// still wins (the per-key reads below override presets by design), so a
	// saved Vanilla INI (writes colorFilterEnable=0) round-trips unchanged.
	{
		int cfEnableDefault = (c->preset == PRESET_VANILLA || c->preset == PRESET_VANILLA_QOL)
			? (int)c->colorFilterEnable : 1;
		cfEnableSetUserIntent(c, (RwBool)readint(cfg.get("SkyGfx", "colorFilterEnable", ""), cfEnableDefault));
	}
	dbglog("Config: pipeline=%d buildingPipe=%d vehiclePipe=%d colorFilter=%d pipelineOverride=%d colorFilterEnable=%d",
		c->pipeline, c->buildingPipe, c->vehiclePipe, c->colorFilter, c->pipelineOverride, c->colorFilterEnable);
	c->radiosityEnable = readint(cfg.get("SkyGfx", "radiosityEnable", ""), legacyIni ? 1 : 0); // non-legacy default 0: 2026-12-18 regression class (see note above)
	c->radiosityAO = readint(cfg.get("SkyGfx", "radiosityAO", ""), 0);
	c->radiosityAOStrength = readfloat(cfg.get("SkyGfx", "radiosityAOStrength", ""), 0.5f);
	c->grainEnable = readint(cfg.get("SkyGfx", "grainEnable", ""), 1);
	c->postfxDumpDebug = readint(cfg.get("SkyGfx", "postfxDumpDebug", ""), 0);
	c->postfxDumpDebug = 0;	// purged diagnostic dump key baked OFF (live INI value)

	// GTA IV grade enable (ordinary effect bool, Config::ivGradeEnable).
	// Order: after the pipe/filter reads above, before the [GTAIV] alias
	// block below so ivTone can win. New key wins; the legacy [SkyGfx] key
	// (old name, read as a string below) is migrated; absent both defaults
	// from the IV pipe/filter family.
	// ivGradeExplicit = an explicit ivGradeEnable or legacy ivMode key was
	// present; the [GTAIV] alias block re-evaluates the family default only
	// when it is false (see below).
	// PRESET OWNERSHIP: every preset row carries an ivGradeEnable column
	// (IV presets 1, all others 0), so a real preset "provides a grade".
	// ABSENT keys (and any key in a legacy INI) keep the preset value: the
	// old ivMode=0 in a stale file can never zero the IV preset's grade=1.
	// An explicit ivGradeEnable / legacy ivMode on a MODERN INI now applies
	// on top of the preset ([PresetOverride] receipt via skipPresetOwned) —
	// same override contract as every other preset-owned column.
	// CUSTOM: new ivGradeEnable wins; legacy [SkyGfx] ivMode applies ONLY
	// when ivGradeEnable is absent (receipt once); both absent -> family default.
	bool ivGradeExplicit = false;
	std::string gradeRaw = cfg.get("SkyGfx", "ivGradeEnable", "");
	std::string legacyRaw = cfg.get("SkyGfx", "ivMode", "");
	if(presetOwned && legacyIni){
		skipPresetOwned("ivGradeEnable");	// legacy INI: [PresetOwn] receipt, value ignored
		skipPresetOwned("ivMode");
		ivGradeExplicit = true;
	}else if(presetOwned && gradeRaw.empty() && legacyRaw.empty()){
		ivGradeExplicit = true;	// absent keys: the preset value stands (no receipt)
	}else{
		if(presetOwned){	// modern INI with an explicit key: bounded [PresetOverride] receipt
			if(!gradeRaw.empty())
				skipPresetOwned("ivGradeEnable");
			if(!legacyRaw.empty())
				skipPresetOwned("ivMode");
		}
		ivGradeExplicit = !gradeRaw.empty() || !legacyRaw.empty();
		if(!gradeRaw.empty()){
			c->ivGradeEnable = readint(gradeRaw, 0) ? 1 : 0;
			if(!legacyRaw.empty() && dbglog_first("IVMigrate_ivMode_ignored"))
				dbglog("[IVMigrate] key=ivMode raw=%s ignored: ivGradeEnable present", legacyRaw.c_str());
		}else{
			if(!legacyRaw.empty()){
				int legacyVal = readint(legacyRaw, 0) ? 1 : 0;
				if(dbglog_first("IVMigrate_ivMode"))
					dbglog("[IVMigrate] key=ivMode value=%d -> ivGradeEnable", legacyVal);
				c->ivGradeEnable = legacyVal;
			}else{
				bool ivFamily = c->buildingPipe == BUILDING_GTAIV ||
				                c->vehiclePipe == CAR_GTAIV ||
				                c->colorFilter == COLORFILTER_GTAIV;
				c->ivGradeEnable = ivFamily ? 1 : 0;
			}
		}
	}

	c->ivDesaturation = readfloat(cfg.get("SkyGfx", "ivDesaturation", ""), c->ivDesaturation);
	c->ivGamma = readfloat(cfg.get("SkyGfx", "ivGamma", ""), c->ivGamma);
	// [dead] ivSaturation / ivCurves — purged (INI slimming): no shader stage
	// reads them (postfx_ivgrade_draw.cpp:40 "NO shader consumer"). Read-to-
	// track only; logIvDeadKey keeps reporting the ignored key in the log.
	cfg.get("SkyGfx", "ivSaturation", "");
	cfg.get("SkyGfx", "ivCurves", "");
	logIvDeadKey("ivSaturation");
	logIvDeadKey("ivCurves");
	c->ivVignetteIntensity = readfloat(cfg.get("SkyGfx", "ivVignetteIntensity", ""), c->ivVignetteIntensity);
	c->ivVignetteRadius = readfloat(cfg.get("SkyGfx", "ivVignetteRadius", ""), c->ivVignetteRadius);
	c->ivVignetteContrast = readfloat(cfg.get("SkyGfx", "ivVignetteContrast", ""), c->ivVignetteContrast);
	c->ivBloomIntensity = readfloat(cfg.get("SkyGfx", "ivBloomIntensity", ""), c->ivBloomIntensity);
	c->ivExposure = readfloat(cfg.get("SkyGfx", "ivExposure", ""), c->ivExposure);
	// iv* floats: finite sane ranges (iv-settings-audit.md kill path 5 - the
	// grade shader does rcp(ivVignetteRadius) and std::stof accepts "nan").
	clampIvGradeParams(c, &presetSeed);
	iniOverrideF(cfg, "SkyGfx", "ivVignetteRadius", presetSeed.ivVignetteRadius, c->ivVignetteRadius);

	// [GTAIV] alias migration. The four live legacy keys map onto ordinary
	// fields at load, then normalise to -1 in memory (consumed, never
	// deleted from the user's INI). The four dead keys stay stored as-is
	// with [IVDeadKey] receipts (no render consumer). Section value wins,
	// [SkyGfx] stays the legacy fallback (m0197 contract), absent -> -1.
	{
		int ivB = clampIvSub(readint2(cfg, "GTAIV", "ivBuilding", -1));
		int ivV = clampIvSub(readint2(cfg, "GTAIV", "ivVehicle", -1));
		int ivCF = clampIvSub(readint2(cfg, "GTAIV", "ivColorFilter", -1));
		int ivT = clampIvSub(readint2(cfg, "GTAIV", "ivTone", -1));
		bool pipesChanged = false;

		if(presetOwned){
			// PRESET OWNERSHIP: the preset owns pipes/filter/grade; legacy
			// [GTAIV] aliases are only consumed (normalised to -1 below),
			// never applied on top of a selected preset.
			if((ivB != -1 || ivV != -1 || ivCF != -1 || ivT != -1) &&
			   dbglog_first("IVMigrate_preset_ignored"))
				dbglog("[PresetOwn] [GTAIV] aliases building=%d vehicle=%d colorFilter=%d tone=%d ignored: gamePreset=%s(%d) owns them",
					ivB, ivV, ivCF, ivT, presetNames[gamePreset], gamePreset);
		}else{
		if(ivB == 1){
			if(c->buildingPipe != BUILDING_GTAIV){
				c->buildingPipe = BUILDING_GTAIV;
				pipesChanged = true;
			}
			if(dbglog_first("IVMigrate_ivBuilding_1"))
				dbglog("[IVMigrate] key=ivBuilding value=1 -> field=buildingPipe(%d)", c->buildingPipe);
		}else if(ivB == 0 && c->buildingPipe == BUILDING_GTAIV){
			c->buildingPipe = BUILDING_PS2;
			pipesChanged = true;
			if(dbglog_first("IVMigrate_ivBuilding_0"))
				dbglog("[IVMigrate] key=ivBuilding value=0 -> field=buildingPipe(%d)", c->buildingPipe);
		}
		if(ivV == 1){
			if(c->vehiclePipe != CAR_GTAIV){
				c->vehiclePipe = CAR_GTAIV;
				pipesChanged = true;
			}
			if(dbglog_first("IVMigrate_ivVehicle_1"))
				dbglog("[IVMigrate] key=ivVehicle value=1 -> field=vehiclePipe(%d)", c->vehiclePipe);
		}else if(ivV == 0 && c->vehiclePipe == CAR_GTAIV){
			c->vehiclePipe = CAR_PS2;
			pipesChanged = true;
			if(dbglog_first("IVMigrate_ivVehicle_0"))
				dbglog("[IVMigrate] key=ivVehicle value=0 -> field=vehiclePipe(%d)", c->vehiclePipe);
		}
		if(ivCF == 1){
			if(c->colorFilter != COLORFILTER_GTAIV){
				c->colorFilter = COLORFILTER_GTAIV;
				pipesChanged = true;
			}
			if(dbglog_first("IVMigrate_ivColorFilter_1"))
				dbglog("[IVMigrate] key=ivColorFilter value=1 -> field=colorFilter(%d)", c->colorFilter);
		}else if(ivCF == 0 && c->colorFilter == COLORFILTER_GTAIV){
			c->colorFilter = COLORFILTER_PC;
			pipesChanged = true;
			if(dbglog_first("IVMigrate_ivColorFilter_0"))
				dbglog("[IVMigrate] key=ivColorFilter value=0 -> field=colorFilter(%d)", c->colorFilter);
		}
		if(ivT == 0 || ivT == 1){
			c->ivGradeEnable = ivT;
			if(dbglog_first("IVMigrate_ivTone"))
				dbglog("[IVMigrate] key=ivTone value=%d -> field=ivGradeEnable(%d)", ivT, ivT);
		}

		// Re-evaluate the IV grade family default AFTER the aliases: the
		// earlier default ran before this block, so an alias-only old INI
		// ([GTAIV] ivBuilding=1 / ivVehicle=1 / ivColorFilter=1 with no
		// ivGradeEnable, ivMode or ivTone) migrated the pipes but left the
		// grade off. Explicit ivGradeEnable / legacy ivMode (ivGradeExplicit)
		// still win; ivTone (applied above) wins over the family default.
		if(!ivGradeExplicit && ivT == -1){
			bool ivFamily = c->buildingPipe == BUILDING_GTAIV ||
			                c->vehiclePipe == CAR_GTAIV ||
			                c->colorFilter == COLORFILTER_GTAIV;
			c->ivGradeEnable = ivFamily ? 1 : 0;
		}
		}

		// Live alias fields consumed: normalised to -1.
		c->ivBuilding = -1;
		c->ivVehicle = -1;
		c->ivColorFilter = -1;
		c->ivTone = -1;

		// Dead keys — purged (INI slimming): no storage any more; the reads stay
		// tracked so old [GTAIV] sections stay out of the unknown-key report
		// and the [IVDeadKey] receipts keep firing (iv-mode-rework-plan).
		readint2(cfg, "GTAIV", "ivWater", -1);
		readint2(cfg, "GTAIV", "ivShadows", -1);
		readint2(cfg, "GTAIV", "ivPeds", -1);
		readint2(cfg, "GTAIV", "ivWeather", -1);
		logIvDeadKey("ivWater");
		logIvDeadKey("ivShadows");
		logIvDeadKey("ivPeds");
		logIvDeadKey("ivWeather");

		if(pipesChanged)
			derivePipelineFromPipes(c);
	}
	c->ivGradeMask = readint(cfg.get("SkyGfx", "ivGradeMask", ""), 0x7F);

	privateHooks = readint(cfg.get("SkyGfx", "privateHooks", ""), 0);
	privateHooks = false;	// purged debug-hook key baked OFF (INI slimming)
	// Assigned (not only set-on-1): a reload with forceWindShader=0 must clear
	// the global, like privateHooks/disableClouds below.
	forceWindShader = readint(cfg.get("SkyGfx", "forceWindShader", ""), 0) != 0;
	forceWindShader = false;	// purged experiment key baked OFF (INI slimming)

	// PBR ambient floor / tonemap black lift (opt-in; 0.0 = off)
	c->pbrAmbientFloor = readfloat(cfg.get("SkyGfx", "pbrAmbientFloor", ""), 0.0f);
	c->pbrIblAmbientWeight = readfloat(cfg.get("SkyGfx", "pbrIblAmbientWeight", ""), 0.5f);
	// Menu range is [0..2] (debugmenu_ui.cpp IBL ambient weight rows); clamp
	// hand-edited INIs so the PBR ambient term cannot go negative or blow up.
	c->pbrIblAmbientWeight = clampFloat(c->pbrIblAmbientWeight, 0.0f, 2.0f);
	iniOverrideF(cfg, "SkyGfx", "pbrIblAmbientWeight", presetSeed.pbrIblAmbientWeight, c->pbrIblAmbientWeight);
	c->ambientNightClamp = readint(cfg.get("SkyGfx", "ambientNightClamp", ""), legacyIni ? 0 : 1);
	c->tonemapBlackLift = readfloat(cfg.get("SkyGfx", "tonemapBlackLift", ""), 0.0f);
	// Non-prelit prelight fallback (VS c28.x, main_vehiclePBR) — default ON
	// at 0.15 because SA vehicle geometry is never prelit and the legacy 0
	// is exactly the black-silhouette bug; 0 restores legacy behaviour.
	c->vehPrelightFallback = readfloat(cfg.get("SkyGfx", "vehPrelightFallback", ""), 0.15f);	// vehicle pipe only
	c->vehPrelightFallback = clampFloat(c->vehPrelightFallback, 0.0f, 1.0f);

	// Modern/Env reflection-model terms (VehiclePBR_Modern main()); see the
	// field-by-field rationale in skygfx.h. 0 = legacy Modern behaviour for
	// the three switches, so the old look is always one key away.
	c->vehEnvFallback      = readint(cfg.get("SkyGfx", "vehEnvFallback", ""), 1);	// vehicle pipe only
	c->vehEnvStrengthMode  = readint(cfg.get("SkyGfx", "vehEnvStrengthMode", ""), 1);	// vehicle pipe only
	c->vehEnvMask          = readint(cfg.get("SkyGfx", "vehEnvMask", ""), 1);	// vehicle pipe only
	c->vehWetEnv           = readint(cfg.get("SkyGfx", "vehWetEnv", ""), 1);	// vehicle pipe only
	c->vehEnvGlint = readfloat(cfg.get("SkyGfx", "vehEnvGlint", ""), 0.0f);	// vehicle pipe only
	c->vehEnvGlint = clampFloat(c->vehEnvGlint, 0.0f, 1.0f);
	// ---- UNIFIED VEHICLE SYSTEM (docs/reports/vehicle-unification.md) ----
	// 0 = inherit the style preset / auto style. All builder/read defaults 0.
	{
		std::string vs = cfg.get("SkyGfx", "vehicleStyle", "");
		int sv = readint(vs, 0);
		if(!vs.empty()){
			if(vs=="ps2"||vs=="PS2") sv = 1;
			else if(vs=="xbox"||vs=="Xbox") sv = 2;
			else if(vs=="vc"||vs=="VC"||vs=="vcs") sv = 3;
			else if(vs=="sa_classic"||vs=="sa"||vs=="SA") sv = 4;
			else if(vs=="modern"||vs=="Modern") sv = 5;
			else if(vs=="mcla"||vs=="MCLA") sv = 6;
			else if(vs=="gtaiv"||vs=="iv"||vs=="IV") sv = 7;
			else if(vs=="gtav"||vs=="gta5"||vs=="GTA5") sv = 8;
			else if(vs=="gta6"||vs=="gta_vi") sv = 9;
			else if(vs=="auto"||vs=="Auto") sv = 0;
		}
		c->vehicleStyle     = clampInt(sv, 0, 9);
		c->vehGlassOpacity  = readfloat(cfg.get("SkyGfx", "vehGlassOpacity", ""), 0.0f);
		c->vehGlassFresnel  = readfloat(cfg.get("SkyGfx", "vehGlassFresnel", ""), 0.0f);
		c->vehCabinLight    = readfloat(cfg.get("SkyGfx", "vehCabinLight", ""), 0.0f);
		c->vehMatteThreshold= readfloat(cfg.get("SkyGfx", "vehMatteThreshold", ""), 0.0f);
		c->vehWheelClipAlpha= readfloat(cfg.get("SkyGfx", "vehWheelClipAlpha", ""), 0.0f);
		c->vehRimLight      = readfloat(cfg.get("SkyGfx", "vehRimLight", ""), 0.0f);
		c->vehPaintClearcoat= readfloat(cfg.get("SkyGfx", "vehPaintClearcoat", ""), 0.0f);
		c->vehChromeTexDetail = readfloat(cfg.get("SkyGfx", "vehChromeTexDetail", ""), 0.0f);
		c->vehChromeRoughness = readfloat(cfg.get("SkyGfx", "vehChromeRoughness", ""), 0.0f);
	}
	
	// CLASS 2: Missing INI reads (write-only keys, never read back)
	// Height Fog
	c->heightFogEnable = readint(cfg.get("SkyGfx", "heightFogEnable", ""), legacyIni ? 0 : c->heightFogEnable);
	c->heightFogDensity = readfloat(cfg.get("SkyGfx", "heightFogDensity", ""), c->heightFogDensity);
	c->heightFogHeightFalloff = readfloat(cfg.get("SkyGfx", "heightFogHeightFalloff", ""), c->heightFogHeightFalloff);
	c->heightFogStartHeight = readfloat(cfg.get("SkyGfx", "heightFogStartHeight", ""), c->heightFogStartHeight);
	c->heightFogR = readfloat(cfg.get("SkyGfx", "heightFogR", ""), c->heightFogR);
	c->heightFogG = readfloat(cfg.get("SkyGfx", "heightFogG", ""), c->heightFogG);
	c->heightFogB = readfloat(cfg.get("SkyGfx", "heightFogB", ""), c->heightFogB);
	c->heightFogTimecycleScale = readfloat(cfg.get("SkyGfx", "heightFogTimecycleScale", ""), c->heightFogTimecycleScale);
	
	// God Rays
	c->godRaysEnable = readint(cfg.get("SkyGfx", "godRaysEnable", ""), legacyIni ? 0 : c->godRaysEnable);
	c->godRaysExposure = readfloat(cfg.get("SkyGfx", "godRaysExposure", ""), c->godRaysExposure);
	c->godRaysDecay = readfloat(cfg.get("SkyGfx", "godRaysDecay", ""), c->godRaysDecay);
	c->godRaysDensity = readfloat(cfg.get("SkyGfx", "godRaysDensity", ""), c->godRaysDensity);
	c->godRaysWeight = readfloat(cfg.get("SkyGfx", "godRaysWeight", ""), c->godRaysWeight);
	c->godRaysNumSamples = readint(cfg.get("SkyGfx", "godRaysNumSamples", ""), c->godRaysNumSamples);
	
	// SSAO overhaul — fallback defaults are the DOCUMENTED skygfx.h:343-347
	// values, NOT the Config field. `Config configs[10]` zero-inits (main.cpp:64),
	// so self-fallback (`c->field`) inherited 0 whenever the key was missing:
	// temporal OFF, blurPasses 0 (blur dead), blurRadius 0, depthThreshold 0 —
	// the exact menu state that produced the unblurred hard AO silhouette.
	c->ssaoTemporalEnable = readint(cfg.get("SkyGfx", "ssaoTemporalEnable", ""), legacyIni ? 0 : 1);
	c->ssaoTemporalBlend = readfloat(cfg.get("SkyGfx", "ssaoTemporalBlend", ""), 0.1f);
	c->ssaoBlurPasses = readint(cfg.get("SkyGfx", "ssaoBlurPasses", ""), 2);
	// Same bounds as the menu row (debugmenu_ui.cpp rI 0..3): the blur loop
	// at postfx.cpp:6441 runs this count of fullscreen passes verbatim.
	c->ssaoBlurPasses = clampInt(c->ssaoBlurPasses, 0, 3);
	c->ssaoBlurRadius = readfloat(cfg.get("SkyGfx", "ssaoBlurRadius", ""), 3.0f);
	c->ssaoDepthThreshold = readfloat(cfg.get("SkyGfx", "ssaoDepthThreshold", ""), 0.01f);
	c->depthPrepassEnable = readint(cfg.get("SkyGfx", "depthPrepassEnable", ""), c->depthPrepassEnable);

	// SSAO lighting-aware integration (2026-12-31). Literal defaults, NOT
	// `c->field` (Config is zero-inited -> intensity 0 = AO silently dead):
	// 0.60 strength, 0.03 m bias, 0.85 sun gate, fade band 50..85 m, debug 0.
	// All six are clamped to their row bounds so no writer (INI, DebugMenu)
	// can ship NaN/out-of-range values into the shader constants.
	c->ssaoIntensity = clampFloat(readfloat(cfg.get("SkyGfx", "ssaoIntensity", ""), 0.60f), 0.0f, 1.0f);
	c->ssaoBias = clampFloat(readfloat(cfg.get("SkyGfx", "ssaoBias", ""), 0.03f), 0.0f, 0.5f);
	c->ssaoLightGate = clampFloat(readfloat(cfg.get("SkyGfx", "ssaoLightGate", ""), 0.85f), 0.0f, 1.0f);
	c->ssaoFadeStart = clampFloat(readfloat(cfg.get("SkyGfx", "ssaoFadeStart", ""), 50.0f), 10.0f, 300.0f);
	c->ssaoFadeEnd = clampFloat(readfloat(cfg.get("SkyGfx", "ssaoFadeEnd", ""), 85.0f), 11.0f, 400.0f);
	if(c->ssaoFadeEnd <= c->ssaoFadeStart)
		c->ssaoFadeEnd = c->ssaoFadeStart + 1.0f;
	c->ssaoDebugView = clampInt(readint(cfg.get("SkyGfx", "ssaoDebugView", ""), 0), 0, 2);
	
	// SSS post-process
	c->sssPostProcessStrength = readfloat(cfg.get("SkyGfx", "sssPostProcessStrength", ""), c->sssPostProcessStrength);	// ped pipe only
	c->sssPostProcessRadius = readfloat(cfg.get("SkyGfx", "sssPostProcessRadius", ""), c->sssPostProcessRadius);	// ped pipe only
	// sssPostProcessThreshold: RETIRED. Nothing ever read it - the SSS blur
	// pass and its gate live in chars.cpp (chars_drawSSSBlur) and never
	// consumed a depth threshold. The INI key is still accepted but ignored.
	// The Config field itself stays: the struct is append-only (removing a
	// mid-struct field shifts every later offset) and debugmenu_ui.cpp still
	// has a slider bound to it - both outside this change's write scope.
	// c->sssPostProcessThreshold = readfloat(cfg.get("SkyGfx", "sssPostProcessThreshold", ""), c->sssPostProcessThreshold);
	// Ambient-match boost: documented default 1.0 (absent key = keep the
	// current look), literal because Config configs[10] zero-inits — c->field
	// would silently disable the SSS ambient match.
	c->sssAmbientBoost = readfloat(cfg.get("SkyGfx", "sssAmbientBoost", ""), 1.0f);	// ped pipe only
	
	// Skin/hair/vegetation enhancement sub-keys — accepted-and-ignored
	// (2026-12-31 INI slimming): zero render consumers outside read/save/menu
	// (spec-match-audit.md I6; Implemented Features.md marks them inert).
	// Read only to keep old INIs out of the unknown-key report; the fields
	// stay (menu rows compile) at their preset value. Delete with the rows.
	static const char *const kPurgedEnhanceKeys[] = {
		"skinWrapFactor", "skinSpecularPower", "skinSpecularStrength",
		"hairAnisotropicPower", "hairAnisotropicStrength", "hairSSSStrength",
		"vegetationSSSStrength", "vegetationAmbientBoost", NULL
	};
	for(int i = 0; kPurgedEnhanceKeys[i]; i++)
		cfg.get("SkyGfx", kPurgedEnhanceKeys[i], "");
	c->skinSSSStrength = readfloat(cfg.get("SkyGfx", "skinSSSStrength", ""), c->skinSSSStrength);	// ped pipe only (live: chars_render)

	// CLASS 3: round-trip fixes — keys saveConfig writes / the menu mutates
	// but readIni never read back (the preset block used to force them)
	c->sssPostProcessEnable = readint(cfg.get("SkyGfx", "sssPostProcessEnable", ""), legacyIni ? 0 : c->sssPostProcessEnable);	// ped pipe only
	c->skinEnhanceEnable = readint(cfg.get("SkyGfx", "skinEnhanceEnable", ""), legacyIni ? 0 : c->skinEnhanceEnable);	// ped pipe only
	// hairEnhanceEnable / vegetationEnhanceEnable — purged dead keys (their
	// sub-keys have no render consumer): read-to-track, value discarded.
	cfg.get("SkyGfx", "hairEnhanceEnable", "");
	cfg.get("SkyGfx", "vegetationEnhanceEnable", "");

	// Screen-space SSS (menu-exposed; previously neither saved nor read)
	// sssEnable is now the master switch consulted by chars_drawSSSBlur —
	// absent key defaults to ON (1) so a fresh install keeps the previous
	// behaviour where sssPostProcessEnable alone gated the pass.
	c->sssEnable = readint(cfg.get("SkyGfx", "sssEnable", ""), legacyIni ? 0 : 1);	// ped pipe only
	// sss* layer intensities — purged dead keys (0 render consumers; the live
	// SSS master/blur are sssEnable + sssPostProcess*): read-to-track only.
	cfg.get("SkyGfx", "sssIntensity", "");
	cfg.get("SkyGfx", "sssVegIntensity", "");
	cfg.get("SkyGfx", "sssSkinIntensity", "");
	cfg.get("SkyGfx", "sssClothIntensity", "");

	// c->preset was already resolved with `gamePreset` in the preset block
	// above (ApplyPreset sets it, CUSTOM otherwise). The old trailing
	// re-read clobbered it on every load and defeated the preset.
	
	// Forward+ tiled lighting
	c->forwardPlusEnable = readint(cfg.get("SkyGfx", "forwardPlusEnable", ""), legacyIni ? 0 : 1);
	
	// Sun corona
	// Literal documented defaults (skygfx.h:388-391), not c->field: configs[]
	// is zero-initialised, so a self-fallback made every fresh INI load 0 and
	// the sun black (Weather_ApplySunConfig gates on != 1.0f).
	c->sunCoronaIntensity = readfloat(cfg.get("SkyGfx", "sunCoronaIntensity", ""), 0.4f);
	c->sunCoreIntensity = readfloat(cfg.get("SkyGfx", "sunCoreIntensity", ""), 0.6f);
	c->sunStreakIntensity = readfloat(cfg.get("SkyGfx", "sunStreakIntensity", ""), 0.5f);
	c->sunStreakSize = readfloat(cfg.get("SkyGfx", "sunStreakSize", ""), 0.6f);
	
	// Normal buffer
	// normalBufferOffset / normalBufferScale retired (native-first normal
	// plan) - keys accepted but ignored.
	// c->normalBufferOffset = readfloat(cfg.get("SkyGfx", "normalBufferOffset", ""), c->normalBufferOffset);
	// c->normalBufferScale = readfloat(cfg.get("SkyGfx", "normalBufferScale", ""), c->normalBufferScale);
	
	// Pipe chain
	// pipeChainIntensity: single read site (above, next to pipeChainEnable).
	// The old second read here used c->pipeChainIntensity as its own fallback,
	// so it was a no-op whenever the first read ran - but it silently broke
	// any change to the first site's default.
	
	// Water pipe (procedural PBR water — Water_VS / Water_Parallax).
	// Never wired before: configs[] zero-init left waterParallaxEnable=0, so the
	// gate in waterPipe_setRenderState() always failed while the hook still
	// replaced the game's water draw (stale PBR shaders = garbage water).
	c->waterParallaxEnable = readint(cfg.get("SkyGfx", "waterParallaxEnable", ""), legacyIni ? 0 : 1);	// water pipe only
	c->waterParallaxScale = readfloat(cfg.get("SkyGfx", "waterParallaxScale", ""), 1.0f);	// water pipe only
	c->waterNormalStrength = readfloat(cfg.get("SkyGfx", "waterNormalStrength", ""), 1.0f);	// water pipe only
	c->waterFresnelPower = readfloat(cfg.get("SkyGfx", "waterFresnelPower", ""), 5.0f);	// water pipe only
	c->waterSpecularPower = readfloat(cfg.get("SkyGfx", "waterSpecularPower", ""), 512.0f);	// water pipe only
	c->waterSpecularIntensity = readfloat(cfg.get("SkyGfx", "waterSpecularIntensity", ""), 1.0f);	// water pipe only
	c->waterUnderwaterFog = readfloat(cfg.get("SkyGfx", "waterUnderwaterFog", ""), 1.0f);
	c->waterFoamThreshold = readfloat(cfg.get("SkyGfx", "waterFoamThreshold", ""), 0.6f);	// water pipe only
	c->waterFoamSoftness = readfloat(cfg.get("SkyGfx", "waterFoamSoftness", ""), 0.2f);	// water pipe only
	c->waterShallowR = readfloat(cfg.get("SkyGfx", "waterShallowR", ""), 0.13f);	// water pipe only
	c->waterShallowG = readfloat(cfg.get("SkyGfx", "waterShallowG", ""), 0.45f);	// water pipe only
	c->waterShallowB = readfloat(cfg.get("SkyGfx", "waterShallowB", ""), 0.55f);	// water pipe only
	c->waterDeepR = readfloat(cfg.get("SkyGfx", "waterDeepR", ""), 0.01f);	// water pipe only
	c->waterDeepG = readfloat(cfg.get("SkyGfx", "waterDeepG", ""), 0.03f);	// water pipe only
	c->waterDeepB = readfloat(cfg.get("SkyGfx", "waterDeepB", ""), 0.08f);	// water pipe only
	// waterReflectionFarClip — purged dead key (0 render consumers,
	// spec-match-audit.md I6): read-to-track, value discarded.
	cfg.get("SkyGfx", "waterReflectionFarClip", "");
	// Water rewrite knobs (Xbox/IV-style water)
	c->waterTileScale = readfloat(cfg.get("SkyGfx", "waterTileScale", ""), 1.0f);	// water pipe only
	c->waterShoreFade = readfloat(cfg.get("SkyGfx", "waterShoreFade", ""), 2.0f);	// water pipe only
	c->waterTranslucency = readfloat(cfg.get("SkyGfx", "waterTranslucency", ""), 1.0f);	// water pipe only
	c->waterReflectionStrength = readfloat(cfg.get("SkyGfx", "waterReflectionStrength", ""), 0.55f);	// water pipe only
	c->waterUseTimecycle = readint(cfg.get("SkyGfx", "waterUseTimecycle", ""), 1);	// water pipe only
	// Water style (Xbox core / GTA IV / GTA V) + quality tiers 0-3
	// (Low/Med/High/Ultra). Style switches the shader entry + constant
	// preset; quality gates cost inside every style. Both accept the numeric
	// spellings too ("0"/"1"/"2" for style).
	static StrAssoc waterStyleMap[] = {
		{"Xbox",  0}, {"0", 0},
		{"IV",    1}, {"GTAIV", 1}, {"1", 1},
		{"V",     2}, {"GTAV",  2}, {"2", 2},
		{"",      0},
	};
	c->waterStyle = StrAssoc::get(waterStyleMap, cfg.get("SkyGfx", "waterStyle", "").c_str());	// water pipe only
	c->waterQuality = readint(cfg.get("SkyGfx", "waterQuality", ""), 3);	// water pipe only
	c->waterQuality = clampInt(c->waterQuality, 0, 3);
	// Gerstner wave displacement (Water_VS c11). height defaults to 0 = no
	// displacement: the water plane must never move by default or it cuts
	// through coast/land. scale/speed are neutral multipliers.
	c->waterWaveHeight = readfloat(cfg.get("SkyGfx", "waterWaveHeight", ""), 0.0f);	// water pipe only
	c->waterWaveScale = readfloat(cfg.get("SkyGfx", "waterWaveScale", ""), 1.0f);	// water pipe only
	c->waterWaveSpeed = readfloat(cfg.get("SkyGfx", "waterWaveSpeed", ""), 1.0f);	// water pipe only
	// Base wave shape: primary wavelength (second wave = length/2) and the
	// angular-rate multiplier. Defaults reproduce the hardcoded 34/17 m and
	// 1.05/1.60 rad/s shape exactly.
	c->waterWaveLength = readfloat(cfg.get("SkyGfx", "waterWaveLength", ""), 34.0f);	// water pipe only
	c->waterWaveRate = readfloat(cfg.get("SkyGfx", "waterWaveRate", ""), 1.0f);	// water pipe only
	// Fresnel-split water composite (defined in waterPipe.cpp, carried to the
	// shader in c11.w): 1 = reflection AND refraction live at every view
	// direction (default), 0 = the legacy lerp(scene, surf, bodyOpacity)
	// composite as a per-user rollback.
	g_waterFresnelSplit = readint(cfg.get("SkyGfx", "waterFresnelSplit", ""), 1);	// water pipe only
	if(g_waterFresnelSplit < 0) g_waterFresnelSplit = 0;
	if(g_waterFresnelSplit > 1) g_waterFresnelSplit = 1;

	// ---- Water style profile overrides (water-modes unification, step 2) ----
	// One mask bit per WaterProfile tunable (waterPipe.h WaterProfileField).
	// The hidden waterOverrides key round-trips the mask AND the values:
	//   waterOverrides=<hex mask>[:<v>,<v>,...]
	// Values are listed in ascending field-bit order, one per set bit. The
	// legacy mask-only form (`waterOverrides=<hex>`) still reads: values stay
	// at the WaterProfile defaults. No comment line, no menu row.
	// OWNERSHIP RULE: a field has exactly one owner. An INI key present in the
	// file owns its field through the uniform parsed above, so the matching
	// override bit is CLEARED here. Only fields with no INI key can be owned
	// by the hidden override mask (edited via the debug menu Water tab and
	// persisted here). waterPipe.cpp merges the mask into the c19-c22 profile
	// upload (ApplyWaterOverrides) and the debug menu Water tab edits it.
	{
		c->waterOverrides.ResetAll();
		std::string ovr = cfg.get("SkyGfx", "waterOverrides", "");
		size_t colon = ovr.find(':');
		c->waterOverrides.mask = (uint32_t)readhex(
			(colon == std::string::npos ? ovr : ovr.substr(0, colon)).c_str());	// water pipe only (hidden)
		// Domain check: only WATER_FIELD_COUNT bits exist.
		if((uint32_t)WATER_FIELD_COUNT < 32u)
			c->waterOverrides.mask &= (1u << (uint32_t)WATER_FIELD_COUNT) - 1u;
		std::string csv = colon == std::string::npos ? std::string() : ovr.substr(colon + 1);
		size_t pos = 0;
		for(uint32_t f = 0; f < (uint32_t)WATER_FIELD_COUNT; f++){
			if(!(c->waterOverrides.mask & (1u << f)))
				continue;
			if(pos >= csv.size()){
				// Legacy mask-only form: keep the bit, values stay default.
				// A new-form list that ran short is dropped instead of
				// restoring a bogus zero.
				if(colon != std::string::npos)
					c->waterOverrides.ClearOverride((WaterProfileField)f);
				continue;
			}
			size_t comma = csv.find(',', pos);
			size_t end = comma == std::string::npos ? csv.size() : comma;
			c->waterOverrides.SetOverride((WaterProfileField)f, readfloat(csv.substr(pos, end - pos)));
			pos = comma == std::string::npos ? csv.size() : comma + 1;
		}
		struct {
			const char *key;
			WaterProfileField field;
		} kProfileKeys[] = {
			{ "waterTileScale",         WATER_FIELD_LAYER1_SCALE },
			{ "waterFresnelPower",      WATER_FIELD_FRESNEL_POWER },
			{ "waterSpecularPower",     WATER_FIELD_SPEC_POWER },
			{ "waterSpecularIntensity", WATER_FIELD_SPEC_INT },
			{ "waterFoamThreshold",     WATER_FIELD_FOAM_THRESH },
		};
		for(size_t i = 0; i < sizeof(kProfileKeys)/sizeof(kProfileKeys[0]); i++)
			if(!cfg.get("SkyGfx", kProfileKeys[i].key, "").empty())
				c->waterOverrides.ClearOverride(kProfileKeys[i].field);	// uniform owns it
	}

	// ===== BACKPORTED CONFIG SURFACE (debug-menu port) =====
	// Readers for the fields appended to Config for the ported ImGui menu.
	// Keys, defaults and clamps mirror the sibling checkout's config.cpp.
	c->altTimecycEnable = readint(cfg.get("SkyGfx", "altTimecycEnable", ""), 0);
	c->altTimecycEnable = 0;	// DEPRECATED (atmosphere-unification.md): consumer removed,
	// read only to keep old INIs silent; field pinned 0 (INI slimming)
	c->ambientFloor = readfloat2(cfg, "Ped", "ambientFloor", 0.10f);
	c->ambientFloor = clampFloat(c->ambientFloor, 0.0f, 0.2f);
	c->ambientClampEnable = readint2(cfg, "Ped", "ambientClampEnable", 0);
	c->ambientClampEnable = clampInt(c->ambientClampEnable, 0, 1);
	c->ambientMult = readfloat2(cfg, "Ped", "ambientMult", 1.0f);
	c->ambientMult = clampFloat(c->ambientMult, 0.0f, 2.0f);
	{
		// Current key: noiseDetail. Legacy keys stay readable.
		std::string nd = cfg.get("SkyGfx", "noiseDetail", "");
		if(nd.empty()) nd = cfg.get("SkyGfx", "stochasticTexturing", "");
		if(nd.empty()) nd = cfg.get("SkyGfx", "stochastic", "");
		c->noiseDetail = readint(nd, c->noiseDetail);
	}
	// Texture pattern breakup on tileable repeats (de-tile): gate + strength.
	// NOT preset-owned (skipPresetOwned is not consulted): a live INI value
	// must be able to toggle it on any pipeline. Missing key = default ON at
	// 0.65; readfloat rejects NaN, then clampDetileConfig bounds 0/1 + 0..1.
	// legacyFaithful forces the gate to 0 in applyLegacyFaithfulOverrides.
	c->textureDetile = readint(cfg.get("SkyGfx", "textureDetile", ""), 1);
	c->textureDetileStrength = readfloat(cfg.get("SkyGfx", "textureDetileStrength", ""), 0.65f);
	clampDetileConfig(c);
	// Detail-map intensity multiplier (detail blend gain). NOT preset-owned:
	// a live INI value applies on any pipeline. Missing key = default 1.15
	// (baseline 1.0 + ~15% "just a lil bit" bump); readfloat rejects NaN.
	c->detailMapIntensity = readfloat(cfg.get("SkyGfx", "detailMapIntensity", ""), 1.15f);
	clampDetailMapIntensity(c);
	// Anisotropic filtering level (device sampler rewrite in
	// pipeline_state.cpp). NOT preset-owned: a live INI value applies on
	// any pipeline. Missing key = default 16 (max AF); 0 = off. Clamped
	// 0..16 here; SkyAnisoLevel also forces 0 under legacyFaithful.
	c->anisoLevel = readint(cfg.get("SkyGfx", "anisoLevel", ""), 16);
	clampAnisoLevel(c);
	c->transparencyEnable = readint2(cfg, "Ped", "transparencyEnable", 0);
	c->transparencyEnable = clampInt(c->transparencyEnable, 0, 1);
	// ---- Purged fix/hygiene keys: accepted-and-ignored, baked ON ----
	// (2026-12-31 INI slimming, docs/reports/ini-slimming.md). The INI value
	// is read ONLY to keep old files out of the unknown-key report, then the
	// field is pinned to the shipped value (the live INI has all of these
	// at 1 / diagLevel 1). Runs BEFORE applyLegacyFaithfulOverrides(), so
	// legacyFaithful still zeroes every lever it owns (ped contract, state
	// shields, effects alpha block). Delete these reads + the menu rows in
	// the joint menu-lane commit.
	c->pedOpaqueContract = readint(cfg.get("SkyGfx", "pedOpaqueContract", ""), 1);	// ped pipe only
	c->pedOpaqueContract = clampInt(c->pedOpaqueContract, 0, 1);
	c->pedOpaqueContract = 1;
	c->pedCullMode = readint(cfg.get("SkyGfx", "pedCullMode", ""), -1);	// ped pipe only
	if(c->pedCullMode < -1 || c->pedCullMode == 0 || c->pedCullMode > 3)
		c->pedCullMode = -1;
	c->pedAlphaTestEnable = readint(cfg.get("SkyGfx", "pedAlphaTestEnable", ""), 1);	// ped pipe only
	c->pedAlphaTestEnable = clampInt(c->pedAlphaTestEnable, 0, 1);
	c->pedAlphaTestEnable = 1;
	c->pedTexResync = readint(cfg.get("SkyGfx", "pedTexResync", ""), 1);	// ped pipe only
	c->pedTexResync = clampInt(c->pedTexResync, 0, 1);
	c->pedTexResync = 1;
	c->moonMaskAlpha = readint(cfg.get("SkyGfx", "moonMaskAlpha", ""), 1);
	c->moonMaskAlpha = clampInt(c->moonMaskAlpha, 0, 1);
	c->moonMaskAlpha = 1;
	c->skidmarkAlphaFix = readint(cfg.get("SkyGfx", "skidmarkAlphaFix", ""), 1);
	c->skidmarkAlphaFix = clampInt(c->skidmarkAlphaFix, 0, 1);
	c->skidmarkAlphaFix = 1;
	c->diagLevel = readint(cfg.get("SkyGfx", "diagLevel", ""), 0);
	c->diagLevel = 1;	// diagnostic verbosity baked at the live value (throttled receipts)
	c->texAlphaClassify = readint2(cfg, "Effects", "texAlphaClassify", 1);
	c->texAlphaClassify = clampInt(c->texAlphaClassify, 0, 1);
	c->texAlphaClassify = 1;
	c->stateBaselineEnable = readint2(cfg, "Core", "stateBaselineEnable", 1);
	c->stateBaselineEnable = clampInt(c->stateBaselineEnable, 0, 1);
	c->stateBaselineEnable = 1;
	c->defaultCbShaderHygiene = readint2(cfg, "Core", "defaultCbShaderHygiene", 1);
	c->defaultCbShaderHygiene = clampInt(c->defaultCbShaderHygiene, 0, 1);
	c->defaultCbShaderHygiene = 1;
	c->spriteStateShield = readint(cfg.get("SkyGfx", "spriteStateShield", ""), 1);
	c->spriteStateShield = clampInt(c->spriteStateShield, 0, 1);
	c->spriteStateShield = 1;
	c->coronaBlendShield = readint(cfg.get("SkyGfx", "coronaBlendShield", ""), 1);
	c->coronaBlendShield = clampInt(c->coronaBlendShield, 0, 1);
	c->coronaBlendShield = 1;
	c->spriteFlushShield = readint(cfg.get("SkyGfx", "spriteFlushShield", ""), 1);
	c->spriteFlushShield = clampInt(c->spriteFlushShield, 0, 1);
	c->spriteFlushShield = 1;
	c->effectsAlphaBlock = readint(cfg.get("SkyGfx", "effectsAlphaBlock", ""), 1);
	c->effectsAlphaBlock = clampInt(c->effectsAlphaBlock, 0, 1);
	c->effectsAlphaBlock = 1;
	// [Effects] stack — accepted-and-ignored (2026-12-31 INI slimming): zero
	// draw-path consumers (docs/reports/spec-match-audit.md I6; the particle
	// module is a BACKPORT-TODO stub). Read only to keep old INIs out of the
	// unknown-key report; the fields stay (menu rows still compile) pinned to
	// their shipped values. Delete this block + the fields + the menu rows
	// together in the joint menu-lane commit.
	static const char *const kPurgedEffectKeys[] = {
		"effectsEnable", "fireFxEnable", "smokeFxEnable", "emberFxEnable",
		"fireFxTier", "fireFxMaxPuffs", "fireFxHalfRes", NULL
	};
	for(int i = 0; kPurgedEffectKeys[i]; i++)
		readint2(cfg, "Effects", kPurgedEffectKeys[i], 0);
	c->effectsEnable = 0;
	c->fireFxEnable = 0;
	c->smokeFxEnable = 0;
	c->emberFxEnable = 0;
	c->fireFxTier = 0;
	c->fireFxMaxPuffs = 96;
	c->fireFxHalfRes = 1;
	c->camRasterRepair = readint(cfg.get("SkyGfx", "camRasterRepair", ""), 1);
	c->camRasterRepair = clampInt(c->camRasterRepair, 0, 1);
	c->camRasterRepair = 1;	// purged fix key baked ON (INI slimming)
	c->shadowContractEnable = readint(cfg.get("SkyGfx", "shadowContractEnable", ""), 0);
	c->shadowContractEnable = clampInt(c->shadowContractEnable, 0, 1);
	c->shadowContractEnable = 0;	// purged experiment key baked OFF (shipped default, INI slimming)
	// Sun shadow map M1 (sunShadow.cpp): default 0 = off (no device work).
	c->sunShadowEnable = readint(cfg.get("SkyGfx", "sunShadowEnable", ""), 0);
	c->sunShadowEnable = clampInt(c->sunShadowEnable, 0, 1);
	// Master parity switch (docs/reports/legacy-faithful-plan.md): default 0 = off.
	c->legacyFaithful = readint(cfg.get("SkyGfx", "legacyFaithful", ""), 0);
	c->legacyFaithful = clampInt(c->legacyFaithful, 0, 1);
	if(dbglog_first("LegacyFaithful"))
		dbglog("[LegacyFaithful] enabled=%d", c->legacyFaithful);
	// UI skin/layer switch (IV-layer baseline): default OFF / "SA" (today's look).
	// Read both quoted and bare forms; normalizeUiPresetName strips quotes/WS.
	c->customSkinning = readint(cfg.get("SkyGfx", "customSkinning", ""), 0);
	c->customSkinning = clampInt(c->customSkinning, 0, 1);
	{
		std::string presetRaw = cfg.get("SkyGfx", "ui_preset", "");
		if(presetRaw.empty()) presetRaw = cfg.get("SkyGfx", "uiPreset", "");
		setUiPreset(c->uiPreset, presetRaw.c_str());
	}
	// Radar/map accommodations (V4): -1=auto, 0=off, 1=on.
	c->uiRadarSquare  = readint(cfg.get("SkyGfx", "ui_radar_square",  ""), -1);
	c->uiRadarOverlay = readint(cfg.get("SkyGfx", "ui_radar_overlay", ""), -1);
	c->uiRadarCompass = readint(cfg.get("SkyGfx", "ui_radar_compass", ""), -1);
	clampUiRadarConfig(c);

	// ---- [Race] / [World] (R03) ----
	// Read from [Race]/[World] (primary) with fallback to [SkyGfx] (like
	// ui_preset). Bounded int/float reads + string sanitise (reject .. / abs /
	// ':'), clamped below and again in refreshIni/saveConfigTo.
	{
		auto getInt2 = [&](const char *pri, const char *fb, const char *key, int def) -> int {
			std::string v = cfg.get(pri, key, "");
			if(v.empty()) v = cfg.get(fb, key, "");
			return readint(v, def);
		};
		auto getFloat2 = [&](const char *pri, const char *fb, const char *key, float def) -> float {
			std::string v = cfg.get(pri, key, "");
			if(v.empty()) v = cfg.get(fb, key, "");
			return readfloat(v, def);
		};
		auto getStr2 = [&](const char *pri, const char *fb, const char *key) -> std::string {
			std::string v = cfg.get(pri, key, "");
			if(v.empty()) v = cfg.get(fb, key, "");
			return v;
		};

		c->raceEnable = getInt2("Race", "SkyGfx", "raceEnable", 0);
		c->raceUnlockMode = getInt2("Race", "SkyGfx", "raceUnlockMode", 0);
		c->raceHudEnable = getInt2("Race", "SkyGfx", "raceHudEnable", 1);
		c->raceRouteLineEnable = getInt2("Race", "SkyGfx", "raceRouteLineEnable", 1);
		c->raceUnits = getInt2("Race", "SkyGfx", "raceUnits", 0); // 0=km/h default (plan §5.4)
		c->raceDifficulty = getInt2("Race", "SkyGfx", "raceDifficulty", 1); // 0 easy,1 normal,2 hard
		c->raceOpponentsEnable = getInt2("Race", "SkyGfx", "raceOpponentsEnable", 1);
		c->raceRubberbandEnable = getInt2("Race", "SkyGfx", "raceRubberbandEnable", 1);
		c->raceRubberbandStrength = getFloat2("Race", "SkyGfx", "raceRubberbandStrength", 1.0f);
		// raceProgress — purged dead key (0 consumers; race progress lives in
		// progress.dat): read only to keep old INIs out of the unknown-key
		// report, value discarded (INI slimming, ini-slimming.md).
		getInt2("Race", "SkyGfx", "raceProgress", 0);
		c->raceGateDebug = getInt2("Race", "SkyGfx", "raceGateDebug", 0);
		c->raceGateDebug = 0;	// purged debug key baked OFF (shipped default)
		{
			std::string dir = getStr2("Race", "SkyGfx", "raceDataDir");
			char dirBuf[64];
			sanitizeRaceWorldDirName(dir.empty() ? "race" : dir.c_str(), "race", dirBuf);
			strncpy(c->raceDataDir, dirBuf, 63); c->raceDataDir[63] = '\0';
		}

		c->worldAssetPackEnable = getInt2("World", "SkyGfx", "worldAssetPackEnable", 0);
		c->worldZoneEnable = getInt2("World", "SkyGfx", "worldZoneEnable", 0);
		c->betaRestoreEnable = getInt2("World", "SkyGfx", "betaRestoreEnable", 0);
		{
			std::string dir = getStr2("World", "SkyGfx", "worldDataDir");
			char dirBuf[64];
			sanitizeRaceWorldDirName(dir.empty() ? "asset_packs" : dir.c_str(), "asset_packs", dirBuf);
			strncpy(c->worldDataDir, dirBuf, 63); c->worldDataDir[63] = '\0';
		}

		clampRaceWorldConfig(c);
	}
	// Cloud sub-fix keys (cloudNoiseFix/cloudFilterFix/cloudAlphaFix/cloudFogFix/
	// cloudStage0Fix/cloudZFix) + cloudRenderFix removed (cloud-system.md §9):
	// repairs baked in; old keys will surface as unknown once (acceptable).
	// cloudStyle / cloudBlend (2026-12-31 clash switch, cloud-system.md):
	// how the vanilla cloud sprite batch is drawn. Accepts the names
	// vanilla|skygfx|blend (case-insensitive) or 0/1/2; absent/unknown ->
	// skygfx (the shipped enhancement-over-vanilla look, i.e. today's
	// behaviour). cloudBlend only matters for style=blend: it scales the
	// noise drive toward vanilla (0 = vanilla, 1 = full skygfx).
	static StrAssoc cloudStyleMap[] = {
		{"vanilla", 0}, {"0", 0},
		{"skygfx",  1}, {"1", 1},
		{"blend",   2}, {"2", 2},
		{"",        1},
	};
	c->cloudStyle = StrAssoc::get(cloudStyleMap, cfg.get("SkyGfx", "cloudStyle", "").c_str());
	c->cloudStyle = clampInt(c->cloudStyle, 0, 2);
	c->cloudBlend = readfloat(cfg.get("SkyGfx", "cloudBlend", ""), 0.5f);
	c->cloudBlend = clampFloat(c->cloudBlend, 0.0f, 1.0f);
	// buildingPBRWetGGX — purged dead key (0 render consumers, INI slimming):
	// read-to-track only, value discarded; field stays for the menu row.
	cfg.get("SkyGfx", "buildingPBRWetGGX", "");
	c->pipeChainReflEnable = readint(cfg.get("SkyGfx", "pipeChainReflEnable", ""), 0);
	c->pipeChainReflEnable = clampInt(c->pipeChainReflEnable, 0, 1);
	c->reflectionMsaaLevel = readint(cfg.get("SkyGfx", "reflectionMsaaLevel", ""), 0);	// vehicle pipe only
	if(c->reflectionMsaaLevel != 2 && c->reflectionMsaaLevel != 4 && c->reflectionMsaaLevel != 8)
		c->reflectionMsaaLevel = 0;
	c->mirrorDistortionFix = readint(cfg.get("SkyGfx", "mirrorDistortionFix", ""), 0);
	c->mirrorDistortionFix = 1;	// purged fix key baked ON (live INI value, INI slimming)
	c->rwFixesEnable = readint(cfg.get("SkyGfx", "rwFixesEnable", ""), 1);
	c->rwFixesEnable = clampInt(c->rwFixesEnable, 0, 1);
	c->rwFixesEnable = 1;	// purged fix key baked ON (INI slimming)
	// PC quality-of-life fixes (PARITY-5): default 1, clamped 0..1.
	c->pointLightSpriteFix = readint(cfg.get("SkyGfx", "pointLightSpriteFix", ""), 1);
	c->pointLightSpriteFix = clampInt(c->pointLightSpriteFix, 0, 1);
	c->interiorAmbientFix = readint(cfg.get("SkyGfx", "interiorAmbientFix", ""), 1);
	c->interiorAmbientFix = clampInt(c->interiorAmbientFix, 0, 1);
	c->cutsceneGlareFix = readint(cfg.get("SkyGfx", "cutsceneGlareFix", ""), 1);
	c->cutsceneGlareFix = clampInt(c->cutsceneGlareFix, 0, 1);
	c->gpuParticlesEnable = readint(cfg.get("SkyGfx", "gpuParticlesEnable", ""), 0);
	if(c->gpuParticlesEnable) c->gpuParticlesEnable = 1;
	c->grassInstancing = readint(cfg.get("SkyGfx", "grassInstancing", ""), 0);
	if(c->grassInstancing) c->grassInstancing = 1;
	c->grassInstancing = 0;	// purged dead key baked OFF (log-only consumer, INI slimming)
	c->waterReflectionMix = readfloat(cfg.get("SkyGfx", "waterReflectionMix", ""), 0.7f);	// water pipe only
	c->waterShoreFoam = readint(cfg.get("SkyGfx", "waterShoreFoam", ""), 1);	// water pipe only
	c->waterBodyClassify = readint(cfg.get("SkyGfx", "waterBodyClassify", ""), 1);	// water pipe only
	c->waterRefractionValid = readint(cfg.get("SkyGfx", "waterRefractionValid", ""), 1);	// water pipe only
	c->waterCaustics = readint(cfg.get("SkyGfx", "waterCaustics", ""), 1);	// water pipe only
	c->waterSss = readint(cfg.get("SkyGfx", "waterSss", ""), 1);	// water pipe only
	c->waterVolume = readint(cfg.get("SkyGfx", "waterVolume", ""), 1);	// water pipe only
	c->waterShoreFoam = clampInt(c->waterShoreFoam, 0, 1);
	c->waterBodyClassify = clampInt(c->waterBodyClassify, 0, 1);
	c->waterRefractionValid = clampInt(c->waterRefractionValid, 0, 1);
	c->waterCaustics = clampInt(c->waterCaustics, 0, 1);
	c->waterSss = clampInt(c->waterSss, 0, 1);
	c->waterVolume = clampInt(c->waterVolume, 0, 1);
	c->treeFx = readint(cfg.get("SkyGfx", "treeFx", ""), 0);
	c->treeFx = clampInt(c->treeFx, 0, 3);
	// Q28 treeAlphaMipBoost: 1=mip-level cutout-ref compensation for TAC_FADED
	// PBR foliage (TreeAlpha.hlsl c1.w) - default ON (foliage H1 mip erosion fix).
	// 0=off (restores pre-Q28 / today-byte-identical cutout). legacyFaithful zeroed.
	c->treeAlphaMipBoost = readint(cfg.get("SkyGfx", "treeAlphaMipBoost", ""), 1);
	// Q24 bldSplatTerrainOnly: 0=off (default, today byte-identical), 1=require
	// a terrain-class surfaceType before the PBR terrain splat PS may bind.
	c->bldSplatTerrainOnly = readint(cfg.get("SkyGfx", "bldSplatTerrainOnly", ""), 0);
	// Q30 bldTacOpaqueAlphaGuard: 1=gate the TAC_OPAQUE ALWAYS bypass on
	// alpha-carrying formats (default 1 = proven F2 gate, no default
	// regression), 0=off (bypass unchanged). An explicit INI 0/1 wins;
	// legacyFaithful forces 0 in applyLegacyFaithfulOverrides.
	c->bldTacOpaqueAlphaGuard = readint(cfg.get("SkyGfx", "bldTacOpaqueAlphaGuard", ""), 1);
	c->bldTacOpaqueAlphaGuard = 1;	// purged guard key baked ON (legacyFaithful still zeroes it below)
	// Q43 ededWindEnable: 0=off (default, today byte-identical), 1=enable the
	// EDED WIND vertex-shader branch.
	c->ededWindEnable = readint(cfg.get("SkyGfx", "ededWindEnable", ""), 0);
	clampLegacyLevers(c);	// Q28/Q24/Q30/Q43: 0/1 levers
	c->treeWind = readint(cfg.get("SkyGfx", "treeWind", ""), 0);
	if(c->treeWind) c->treeWind = 1;
	c->forwardPlusDebug = readint(cfg.get("SkyGfx", "forwardPlusDebug", ""), 0);
	c->forwardPlusDebug = 0;	// purged debug view key baked OFF (INI slimming)
	c->profilerEnable = readint(cfg.get("SkyGfx", "profilerEnable", ""), 1);
	c->profilerGpuTimers = readint(cfg.get("SkyGfx", "profilerGpuTimers", ""), 0);
	if(c->profilerEnable) c->profilerEnable = 1;
	if(c->profilerGpuTimers) c->profilerGpuTimers = 1;
	c->profilerEnable = 0;		// purged diagnostic key baked OFF (live INI value)
	c->profilerGpuTimers = 0;	// purged diagnostic key baked OFF
	c->dofEnable = readint(cfg.get("SkyGfx", "dofEnable", ""), 0);
	c->dofFocusDistance = readfloat(cfg.get("SkyGfx", "dofFocusDistance", ""), 20.0f);
	if(c->dofFocusDistance < 0.0f) c->dofFocusDistance = 0.0f;
	c->dofFocusRange = readfloat(cfg.get("SkyGfx", "dofFocusRange", ""), 15.0f);
	if(c->dofFocusRange < 0.0f) c->dofFocusRange = 0.0f;
	c->dofBokehRadius = readfloat(cfg.get("SkyGfx", "dofBokehRadius", ""), 4.0f);
	if(c->dofBokehRadius < 0.0f) c->dofBokehRadius = 0.0f;
	c->dofMaxBlur = readfloat(cfg.get("SkyGfx", "dofMaxBlur", ""), 0.5f);
	c->dofMaxBlur = clampFloat(c->dofMaxBlur, 0.0f, 1.0f);
	c->tonemapOperator = readint(cfg.get("SkyGfx", "tonemapOperator", ""), 0);
	c->tonemapOperator = clampInt(c->tonemapOperator, 0, 6);
	// Chroma/contrast trims (saturation-parity.md §6.2) — 1.0 = neutral.
	c->chromaSaturation = readfloat(cfg.get("SkyGfx", "chromaSaturation", ""), 1.0f);
	c->chromaSaturation = clampFloat(c->chromaSaturation, 0.5f, 2.0f);
	c->chromaContrast   = readfloat(cfg.get("SkyGfx", "chromaContrast", ""), 1.0f);
	c->chromaContrast   = clampFloat(c->chromaContrast, 0.8f, 1.4f);
	c->bloomEnable = readint(cfg.get("SkyGfx", "bloomEnable", ""), 0);
	c->bloomQuality = readint(cfg.get("SkyGfx", "bloomQuality", ""), 2);
	c->bloomQuality = clampInt(c->bloomQuality, 0, 3);
	c->bloomThreshold = readfloat(cfg.get("SkyGfx", "bloomThreshold", ""), 1.0f);
	if(c->bloomThreshold < 0.0f) c->bloomThreshold = 0.0f;
	c->bloomIntensity = readfloat(cfg.get("SkyGfx", "bloomIntensity", ""), 0.8f);
	if(c->bloomIntensity < 0.0f) c->bloomIntensity = 0.0f;
	c->sunShaftsEnable = readint(cfg.get("SkyGfx", "sunShaftsEnable", ""), 0);
	c->sunShaftsDensity = readfloat(cfg.get("SkyGfx", "sunShaftsDensity", ""), 0.84f);
	c->sunShaftsDensity = clampFloat(c->sunShaftsDensity, 0.0f, 1.0f);
	c->sunShaftsDecay = readfloat(cfg.get("SkyGfx", "sunShaftsDecay", ""), 1.0f);
	c->sunShaftsDecay = clampFloat(c->sunShaftsDecay, 0.0f, 1.0f);
	c->fxaaEnable = readint(cfg.get("SkyGfx", "fxaaEnable", ""), 0);
	// Bounded effective anti-aliasing receipt (once per process). SMAA/FXAA
	// are mod-side postFX toggles; reflectionMsaaLevel is a mod-side
	// reflection SUPERsample (0/2/4/8, no D3D MSAA anywhere in this tree).
	// GTA SA's own display/anti-aliasing options are never read or written
	// by this file - the mod only layers its own AA on top of them.
	if(dbglog_first("aa_effective_state"))
		dbglog("[AA] effective: smaaEnable=%d fxaaEnable=%d reflectionMsaaLevel=%d gamePreset=%s(%d)",
			(int)c->smaaEnable, (int)c->fxaaEnable, c->reflectionMsaaLevel,
			presetOwned ? presetNames[gamePreset] : "CUSTOM",
			presetOwned ? gamePreset : (int)PRESET_CUSTOM);
	c->grainIntensity = readfloat(cfg.get("SkyGfx", "grainIntensity", ""), 0.0f);
	c->grainIntensity = clampFloat(c->grainIntensity, 0.0f, 1.0f);
	c->caIntensity = readfloat(cfg.get("SkyGfx", "caIntensity", ""), 0.0f);
	c->caIntensity = clampFloat(c->caIntensity, 0.0f, 1.0f);

	// ===== [Shadows] settings surface (SD-F2) =====
	// INERT BY DESIGN: parsed, clamped and round-tripped, but no render path
	// consumes these fields yet. Defaults reproduce today's behaviour.
	// Compat: the old keys map into the new surface when [Shadows] has no
	// value - shadowContractEnable -> shadowMode (Contract), pedShadows ->
	// shadowPed, stencilShadows -> shadowVehicle. A [Shadows] key always wins.
	c->shadowMode = readint2(cfg, "Shadows", "shadowMode", 1);
	if(iniGet2(cfg, "Shadows", "shadowMode").empty() &&
	   !cfg.get("SkyGfx", "shadowContractEnable", "").empty())
		c->shadowMode = c->shadowContractEnable ? 2 : 1;
	c->shadowMode = clampInt(c->shadowMode, 0, 3);
	// Shadow style umbrella + cluster shadow tier (shadow overhaul lane;
	// docs/reports/shadow-system-mcla-rage.md section 7). FEATURE keys.
	c->shadowStyle = clampInt(readint2(cfg, "Shadows", "shadowStyle", 0), 0, 5);
	c->clusterShadowTier = clampInt(readint2(cfg, "Shadows", "clusterShadowTier", 0), 0, 2);
	// [Shadows] dead knobs — accepted-and-ignored (2026-12-31 INI slimming):
	// zero render consumers (spec-match-audit.md I6; shadowMode/shadowDarkness/
	// shadowBias*/shadowPed/shadowVehicle are the live shadow keys). Reads stay
	// tracked; fields stay (menu rows compile) at their shipped values. Delete
	// this block + the fields + the menu rows together.
	static const char *const kPurgedShadowKeys[] = {
		"shadowFilterQuality", "shadowBlendMode", "shadowDecalPass",
		"shadowStatic", NULL
	};
	for(int i = 0; kPurgedShadowKeys[i]; i++)
		readint2(cfg, "Shadows", kPurgedShadowKeys[i], 0);
	c->shadowFilterQuality = 0;
	c->shadowBlendMode = 0;
	c->shadowDecalPass = 1;
	c->shadowStatic = -1;
	c->shadowDarkness = readint2(cfg, "Shadows", "shadowDarkness", 50);
	c->shadowDarkness = clampInt(c->shadowDarkness, 0, 100);
	c->shadowStencilVolumes = readint2(cfg, "Shadows", "shadowStencilVolumes", 1);
	c->shadowStencilVolumes = clampInt(c->shadowStencilVolumes, 0, 1);
	// Per-family toggles: -1 follows the legacy key/game, 0/1 forces.
	c->shadowPed = readint2(cfg, "Shadows", "shadowPed", -1);
	if(iniGet2(cfg, "Shadows", "shadowPed").empty() &&
	   !cfg.get("SkyGfx", "pedShadows", "").empty())
		c->shadowPed = c->pedShadows;
	c->shadowPed = clampInt(c->shadowPed, -1, 1);
	c->shadowVehicle = readint2(cfg, "Shadows", "shadowVehicle", -1);
	if(iniGet2(cfg, "Shadows", "shadowVehicle").empty() &&
	   !cfg.get("SkyGfx", "stencilShadows", "").empty())
		c->shadowVehicle = c->stencilShadows;
	c->shadowVehicle = clampInt(c->shadowVehicle, -1, 1);
	// Runtime shadow bias model (docs/reports/shadow-bias-model.md §3.1).
	// Default 0 = off: every legacy constant/path stays exactly as today.
	c->shadowBiasModel = readint2(cfg, "Shadows", "shadowBiasModel", 0);
	c->shadowBiasModel = clampInt(c->shadowBiasModel, 0, 1);
	c->shadowBiasLift = readfloat2(cfg, "Shadows", "shadowBiasLift", 1.0f);
	if(!(c->shadowBiasLift >= 0.5f)) c->shadowBiasLift = 0.5f;
	if(c->shadowBiasLift > 2.0f) c->shadowBiasLift = 2.0f;
	c->shadowBiasSlope = readfloat2(cfg, "Shadows", "shadowBiasSlope", 1.0f);
	if(!(c->shadowBiasSlope >= 0.0f)) c->shadowBiasSlope = 0.0f;
	if(c->shadowBiasSlope > 4.0f) c->shadowBiasSlope = 4.0f;
	if(dbglog_first("ShadowBias"))
		dbglog("[ShadowBias] enabled=%d lift=%.2f slope=%.2f",
			c->shadowBiasModel, c->shadowBiasLift, c->shadowBiasSlope);

	// Debug toggles (already read above, but ensure they use c->field default)

	// ===== Unknown-key report =====
	// Keys present in the file that no read above asked for: a typo there is
	// silently a default. Keys consumed by other skygfx.ini readers outside
	// this function seed the known set so they are not flagged. Capped.
	if(iniExisted){
		static const char *const kExternalKeys[] = {
			"debugOverlay",        // debug menu overlay init (debugmenu_ui.cpp)
			"enableNormalMaps",    // normalmap.cpp
			"forwardPlusFallback", // forwardplus.cpp FpFallbackEnabled
			"stochastic",          // legacy noiseDetail alias, read only when noiseDetail is absent
			// Retired/purged keys (INI slimming, docs/reports/ini-slimming.md):
			// listed so OLD user INIs stay out of the unknown-key report after
			// their reads were removed. Delete alongside those rows.
			"ragdollEnable",       // removed with the ragdoll/Bullet code
			"normalBufferOffset",  // retired (documented 2026-12-26)
			"normalBufferScale",   // retired (documented 2026-12-26)
			"sssPostProcessThreshold", // retired (no longer written, see readIni)
			NULL
		};
		for(int i = 0; kExternalKeys[i]; i++)
			cfg.readKeys.insert(kExternalKeys[i]);
		int unknown = 0, shown = 0;
		for(auto &sec : cfg){
			for(auto &kv : sec.second){
				const std::string &k = kv.first;
				// Comment/separator lines are stored as keys with empty values;
				// only identifier-shaped names can be real keys.
				if(k.empty() || !(k[0] == '_' || (k[0] >= 'A' && k[0] <= 'Z') || (k[0] >= 'a' && k[0] <= 'z')))
					continue;
				if(cfg.readKeys.count(k))
					continue;
				unknown++;
				if(shown < 10){
					dbglog("[Config] unknown INI key [%s] %s = %s",
						sec.first.c_str(), k.c_str(), kv.second.c_str());
					shown++;
				}
			}
		}
		if(unknown > shown)
			dbglog("[Config] ... %d more unknown INI key(s) not shown", unknown - shown);
	}

	if(!iniExisted){
		// ===== Brand new INI - write all defaults =====
		// ===== Unified Pipeline =====
		cfg.set("SkyGfx", "; =============================================================", "");
		cfg.set("SkyGfx", "; SkyGFX Plus - Ultra Max Deluxe Configuration", "");
		cfg.set("SkyGfx", "; Unified PBR pipeline for all assets", "");
		cfg.set("SkyGfx", "; =============================================================", "");
		cfg.set("SkyGfx", "", "");
		cfg.set("SkyGfx", "; ===== Pipeline (locks building/vehicle pipes) =====", "");
		cfg.set("SkyGfx", "; Options: PBR, PS2, Xbox, Mobile, GTAIV, GTA5", "");
		cfg.set("SkyGfx", "pipeline", "PBR");
		cfg.set("SkyGfx", "gta5Mode", "0");
		cfg.set("SkyGfx", "qualityPreset", "3");  // ULTRA
		cfg.set("SkyGfx", "", "");

		// ===== Legacy/Unused Settings (commented out) =====
		cfg.set("SkyGfx", "; ===== Legacy Settings (ignored when pipeline is set) =====", "");
		cfg.set("SkyGfx", "; buildingPipe", "PBR");
		cfg.set("SkyGfx", "; vehiclePipe", "Modern");
		cfg.set("SkyGfx", "; colorFilter", "VCS");
		cfg.set("SkyGfx", "; radiosity", "Shader");
		cfg.set("SkyGfx", "; vcsTrails", "0");
		cfg.set("SkyGfx", "; doRadiosity", "1");
		cfg.set("SkyGfx", "; ps2ModulateBuilding", "0");
		cfg.set("SkyGfx", "; dualPassBuilding", "1");
		cfg.set("SkyGfx", "; ps2ModulateVehicle", "0");
		cfg.set("SkyGfx", "; dualPassVehicle", "1");
		cfg.set("SkyGfx", "; ps2ModulateGrass", "0");
		cfg.set("SkyGfx", "; grassAddAmbient", "1");
		cfg.set("SkyGfx", "; grassBackfaceCull", "1");
		cfg.set("SkyGfx", "; sunGlare", "1");
		cfg.set("SkyGfx", "; neoWaterDrops", "1");
		cfg.set("SkyGfx", "; detailMaps", "1");
		cfg.set("SkyGfx", "; stochasticTexturing", "1");
		cfg.set("SkyGfx", "; envMapSize", "512");
		cfg.set("SkyGfx", "; envMapFarClipMult", "2.0");
		cfg.set("SkyGfx", "; neoShininessMult", "1.0");
		cfg.set("SkyGfx", "; neoSpecularityMult", "1.0");
		cfg.set("SkyGfx", "", "");

		// ===== Active Settings (Ultra Max Deluxe) =====
		cfg.set("SkyGfx", "; ===== Active Settings (Ultra Max Deluxe) =====", "");
		// ssaoEnable intentionally NOT persisted here: writing "0" froze SSAO
		// off on every later launch (the INI value overrides the preset). With
		// the key absent the qualityPreset decides (ULTRA/HIGH -> enabled);
		// an explicit user value in the INI still wins.
		cfg.set("SkyGfx", "ssaoRadius", "1.0");
		cfg.set("SkyGfx", "ssaoPower", "2.0");
		cfg.set("SkyGfx", "ssaoSampleCount", "16");
		// smaaEnable intentionally NOT persisted here (same class as ssaoEnable
		// above): writing "0" froze SMAA off on every later launch because the
		// explicit INI value wins over the preset. With the key absent the
		// gamePreset seeds it (Maximum -> smaaEnable=1); explicit user values
		// in the INI still win.
		cfg.set("SkyGfx", "motionBlurEnable", "0");  // fresh installs default OFF (was 1: unwanted motion blur)
		cfg.set("SkyGfx", "motionBlurStrength", "0.4");
		cfg.set("SkyGfx", "sssPostProcessEnable", "1");
		cfg.set("SkyGfx", "sssPostProcessStrength", "0.2");
		cfg.set("SkyGfx", "sssEnable", "1");
		cfg.set("SkyGfx", "sssAmbientBoost", "1");
		cfg.set("SkyGfx", "skinEnhanceEnable", "1");
		cfg.set("SkyGfx", "normalMapEnable", "0");
		// ivGradeEnable intentionally NOT persisted here (same class as
		// ssaoEnable/smaaEnable above): writing "0" froze the IV grade off on
		// every later launch (explicit INI wins over the preset). Absent key =>
		// gamePreset seeds it (Maximum -> ivGradeEnable=1); explicit user INI
		// values still win.
		cfg.set("SkyGfx", "ivDesaturation", "0.15");
		cfg.set("SkyGfx", "ivGamma", "1.0");
		cfg.set("SkyGfx", "ivVignetteIntensity", "0.15");
		cfg.set("SkyGfx", "ivVignetteRadius", "0.70");
		cfg.set("SkyGfx", "ivVignetteContrast", "1.5");
		cfg.set("SkyGfx", "ivBloomIntensity", "0.05");
		cfg.set("SkyGfx", "ivExposure", "2.5");

		// ===== Water pipe (procedural PBR water) =====
		cfg.set("SkyGfx", "waterParallaxEnable", "1");
		cfg.set("SkyGfx", "waterParallaxScale", "1.0");
		cfg.set("SkyGfx", "waterNormalStrength", "1.0");
		cfg.set("SkyGfx", "waterFresnelPower", "5.0");
		cfg.set("SkyGfx", "waterSpecularPower", "512.0");
		cfg.set("SkyGfx", "waterSpecularIntensity", "1.0");
		cfg.set("SkyGfx", "waterUnderwaterFog", "1.0");
		cfg.set("SkyGfx", "waterFoamThreshold", "0.6");
		cfg.set("SkyGfx", "waterFoamSoftness", "0.2");
		cfg.set("SkyGfx", "waterShallowR", "0.13");
		cfg.set("SkyGfx", "waterShallowG", "0.45");
		cfg.set("SkyGfx", "waterShallowB", "0.55");
		cfg.set("SkyGfx", "waterDeepR", "0.01");
		cfg.set("SkyGfx", "waterDeepG", "0.03");
		cfg.set("SkyGfx", "waterDeepB", "0.08");
		// Water rewrite knobs (Xbox/IV-style water)
		cfg.set("SkyGfx", "waterTileScale", "1.0");
		cfg.set("SkyGfx", "waterShoreFade", "2.0");
		cfg.set("SkyGfx", "waterTranslucency", "1.0");
		cfg.set("SkyGfx", "waterReflectionStrength", "0.55");
		cfg.set("SkyGfx", "waterUseTimecycle", "1");
		cfg.set("SkyGfx", "; waterStyle: Xbox (default), IV, GTAIV, V, GTAV", "");
		cfg.set("SkyGfx", "waterStyle", "Xbox");
		cfg.set("SkyGfx", "; waterQuality: 0=Low, 1=Med, 2=High, 3=Ultra", "");
		cfg.set("SkyGfx", "waterQuality", "3");
		cfg.set("SkyGfx", "; waterFresnelSplit: 1=fresnel split (default), 0=legacy composite", "");
		cfg.set("SkyGfx", "waterFresnelSplit", "1");
		cfg.set("SkyGfx", "; cloudsEnable: 1=cloud system (default), 0=off", "");
		cfg.set("SkyGfx", "; ambientNightClamp: 1=clamp night ambient to sky luminance (new default), 0=legacy", "");
		cfg.set("SkyGfx", "ambientNightClamp", "1");

		// Sun shadow map M1 (sunShadow.cpp): 0=off (default), 1=on.
		cfg.set("SkyGfx", "; sunShadowEnable: 1=PBR building/PCF sun shadow map (M1), 0=off", "");
		cfg.set("SkyGfx", "sunShadowEnable", "0");

		// Master parity switch (docs/reports/legacy-faithful-plan.md): 0=off (default), 1=legacy-faithful.
		cfg.set("SkyGfx", "; legacyFaithful: 1=skip every mod-only divergence (vanilla SA path), 0=off", "");
		cfg.set("SkyGfx", "legacyFaithful", "0");

		// UI skin/layer switch (IV-layer baseline): default OFF / SA look.
		cfg.set("SkyGfx", "; customSkinning: 1=show UI look/skin option, 0=hidden (default)", "");
		cfg.set("SkyGfx", "customSkinning", "0");
		cfg.set("SkyGfx", "; ui_preset: UI look preset name (SA=San Andreas default, V=GTA V)", "");
		cfg.set("SkyGfx", "ui_preset", "\"SA\"");
		// Radar/map accommodations (V4): -1=auto, 0=off, 1=on.
		cfg.set("SkyGfx", "; ui_radar_square: -1=auto (square when ui_preset=V), 0=vanilla circle, 1=square", "");
		cfg.set("SkyGfx", "ui_radar_square", "-1");
		cfg.set("SkyGfx", "; ui_radar_overlay: -1=auto (off when square), 0=hide oval/ring, 1=show oval/ring", "");
		cfg.set("SkyGfx", "ui_radar_overlay", "-1");
		cfg.set("SkyGfx", "; ui_radar_compass: -1=auto (follow overlay), 0=hide N compass, 1=show N compass", "");
		cfg.set("SkyGfx", "ui_radar_compass", "-1");

		// ===== [Race] / [World] (R03, MCLA-SA definitive edition; defaults off/safe) =====
		cfg.set("Race", "; raceEnable: 0=off (default), 1=enable street-racing side story", "");
		cfg.set("Race", "raceEnable", "0");
		cfg.set("Race", "; raceUnlockMode: 0=story gate (default), 1=always unlocked (dev), 2=never", "");
		cfg.set("Race", "raceUnlockMode", "0");
		cfg.set("Race", "raceHudEnable", "1");
		cfg.set("Race", "raceRouteLineEnable", "1");
		cfg.set("Race", "; raceUnits: 0=km/h (default), 1=mph", "");
		cfg.set("Race", "raceUnits", "0");
		cfg.set("Race", "; raceDifficulty: 0=easy, 1=normal (default), 2=hard", "");
		cfg.set("Race", "raceDifficulty", "1");
		cfg.set("Race", "raceOpponentsEnable", "1");
		cfg.set("Race", "raceRubberbandEnable", "1");
		cfg.set("Race", "raceRubberbandStrength", "1.0");
		cfg.set("Race", "; raceDataDir: relative dir name under game folder (no .. / abs / ':')", "");
		cfg.set("Race", "raceDataDir", "\"race\"");
		cfg.set("World", "; worldAssetPackEnable: 0=off (default), 1=load asset overrides", "");
		cfg.set("World", "worldAssetPackEnable", "0");
		cfg.set("World", "worldZoneEnable", "0");
		cfg.set("World", "betaRestoreEnable", "0");
		cfg.set("World", "; worldDataDir: relative dir name (no .. / abs / ':')", "");
		cfg.set("World", "worldDataDir", "\"asset_packs\"");

		// Q28 tree alpha mip compensation: 0=off (default, today), 1=on.
		cfg.set("SkyGfx", "; treeAlphaMipBoost: 1=mip-compensated foliage cutout ref (TAC_FADED PBR foliage, default), 0=off (restores pre-Q28)", "");
		cfg.set("SkyGfx", "treeAlphaMipBoost", "1");

		// Q24/Q30/Q43 class-G / EDED levers (Q24/Q43 0=off default; Q30 default 1).
		cfg.set("SkyGfx", "; bldSplatTerrainOnly: 1=terrain-class surfaceType only for the PBR terrain splat PS, 0=off", "");
		cfg.set("SkyGfx", "bldSplatTerrainOnly", "0");
		cfg.set("SkyGfx", "; ededWindEnable: 1=enable EDED WIND vertex-shader branch, 0=off", "");
		cfg.set("SkyGfx", "ededWindEnable", "0");

		// Texture pattern breakup (de-tile): fade repeating tile patterns on
		// tileable textures with the utility-noise engine (no artefacts).
		cfg.set("SkyGfx", "; textureDetile: 1=break up repeating tile patterns via the noise engine (default), 0=off", "");
		cfg.set("SkyGfx", "textureDetile", "1");
		cfg.set("SkyGfx", "; textureDetileStrength: breakup strength 0..1 (default 0.65)", "");
		cfg.set("SkyGfx", "textureDetileStrength", "0.65");
		cfg.set("SkyGfx", "; detailMapIntensity: detail-map modulation multiplier 0..3 (default 1.15; 1.0 = baseline)", "");
		cfg.set("SkyGfx", "detailMapIntensity", "1.15");
		cfg.set("SkyGfx", "; anisoLevel: anisotropic filtering level 0..16 (0=off/trilinear, default 16)", "");
		cfg.set("SkyGfx", "anisoLevel", "16");

		// ===== [Shadows] settings surface (live keys; the dead knobs
		// shadowFilterQuality/shadowBlendMode/shadowDecalPass/shadowStatic
		// are purged — INI slimming) =====
		cfg.set("Shadows", "; shadowMode: 0=Off, 1=Legacy (default), 2=Contract, 3=Map", "");
		cfg.set("Shadows", "; shadowStyle: 0=auto 1=legacy 2=modern 3=mcla 4=gtaiv 5=gtav (shadow-system-mcla-rage.md)", "");
		cfg.set("Shadows", "; clusterShadowTier: 0=off 1=projected/stencil 2=small-map (tier>=1 consumer pending)", "");
		cfg.set("Shadows", "shadowMode", "1");
		cfg.set("Shadows", "shadowDarkness", "50");
		cfg.set("Shadows", "shadowStencilVolumes", "1");
		cfg.set("Shadows", "; shadowPed/shadowVehicle: -1 = follow pedShadows/stencilShadows/game, 0/1 = force", "");
		cfg.set("Shadows", "shadowPed", "-1");
		cfg.set("Shadows", "shadowVehicle", "-1");
		cfg.set("Shadows", "; shadowBiasModel: 0=off (default, legacy exact), 1=runtime bias model", "");
		cfg.set("Shadows", "shadowBiasModel", "0");
		cfg.set("Shadows", "shadowBiasLift", "1.0");
		cfg.set("Shadows", "shadowBiasSlope", "1.0");

		// ===== Utility Noise Texture (global) =====
		cfg.set("General", "NoiseQuality", "0");	// 0=32, 1=128, 2=512, >=3=1024
	} else if(!legacyIni) {
		// ===== Existing INI - only add missing keys (preserve user settings) =====
		dbglog("skygfx: INI exists, adding any missing keys");
		
		// Helper lambda to add a key only if not present.
		auto ADD_IF_MISSING = [&](const char *section, const char *key, const std::string &def){
			if(cfg.get(section, key, "").empty()){
				cfg.set(section, key, def);
				iniDirty = true;
			}
		};
		
		// ===== Unified Pipeline =====
		ADD_IF_MISSING("SkyGfx", "pipeline", "PBR");
		ADD_IF_MISSING("SkyGfx", "gta5Mode", std::to_string(c->gta5Mode));
		ADD_IF_MISSING("SkyGfx", "qualityPreset", std::to_string(c->qualityPresetLive));  // live field mirrors the key
		
		// ===== Active Settings (Ultra Max Deluxe) =====
		// ssaoEnable omitted on purpose (see the fresh-INI block): a persisted
		// "0" here disabled SSAO from the second launch on.
		ADD_IF_MISSING("SkyGfx", "ssaoRadius", "1.0");
		ADD_IF_MISSING("SkyGfx", "ssaoPower", "2.0");
		ADD_IF_MISSING("SkyGfx", "ssaoSampleCount", "16");
		// Persist the EFFECTIVE preset/INI value, not a hardcoded 0: writing 0
		// turned SMAA/MB off on the next launch even under ULTRA/HIGH.
		ADD_IF_MISSING("SkyGfx", "smaaEnable", std::to_string(c->smaaEnable));
		ADD_IF_MISSING("SkyGfx", "motionBlurEnable", std::to_string(c->motionBlurEnable));
		ADD_IF_MISSING("SkyGfx", "motionBlurStrength", "0.4");
		ADD_IF_MISSING("SkyGfx", "sssPostProcessEnable", "1");
		ADD_IF_MISSING("SkyGfx", "sssPostProcessStrength", "0.2");
		// Master switch for the SSS family (chars_drawSSSBlur gate). Default ON
		// so a fresh install keeps the pre-gate behaviour (blur ran off
		// sssPostProcessEnable alone).
		ADD_IF_MISSING("SkyGfx", "sssEnable", "1");
		ADD_IF_MISSING("SkyGfx", "sssAmbientBoost", "1");
		ADD_IF_MISSING("SkyGfx", "skinEnhanceEnable", "1");
		ADD_IF_MISSING("SkyGfx", "normalMapEnable", "0");
		ADD_IF_MISSING("SkyGfx", "sunShadowEnable", "0");
		ADD_IF_MISSING("SkyGfx", "legacyFaithful", "0");
		ADD_IF_MISSING("SkyGfx", "customSkinning", "0");
		ADD_IF_MISSING("SkyGfx", "ui_preset", "\"SA\"");
		ADD_IF_MISSING("SkyGfx", "ui_radar_square", "-1");
		ADD_IF_MISSING("SkyGfx", "ui_radar_overlay", "-1");
		ADD_IF_MISSING("SkyGfx", "ui_radar_compass", "-1");
		// [Race] / [World] (R03) — absent-only; respect SkyGfx-fallback if present.
		if(cfg.get("Race", "raceEnable", "").empty() && cfg.get("SkyGfx", "raceEnable", "").empty()){ cfg.set("Race", "raceEnable", "0"); iniDirty = true; }
		if(cfg.get("Race", "raceUnlockMode", "").empty() && cfg.get("SkyGfx", "raceUnlockMode", "").empty()){ cfg.set("Race", "raceUnlockMode", "0"); iniDirty = true; }
		if(cfg.get("Race", "raceHudEnable", "").empty() && cfg.get("SkyGfx", "raceHudEnable", "").empty()){ cfg.set("Race", "raceHudEnable", "1"); iniDirty = true; }
		if(cfg.get("Race", "raceRouteLineEnable", "").empty() && cfg.get("SkyGfx", "raceRouteLineEnable", "").empty()){ cfg.set("Race", "raceRouteLineEnable", "1"); iniDirty = true; }
		if(cfg.get("Race", "raceUnits", "").empty() && cfg.get("SkyGfx", "raceUnits", "").empty()){ cfg.set("Race", "raceUnits", "0"); iniDirty = true; }
		if(cfg.get("Race", "raceDifficulty", "").empty() && cfg.get("SkyGfx", "raceDifficulty", "").empty()){ cfg.set("Race", "raceDifficulty", "1"); iniDirty = true; }
		if(cfg.get("Race", "raceOpponentsEnable", "").empty() && cfg.get("SkyGfx", "raceOpponentsEnable", "").empty()){ cfg.set("Race", "raceOpponentsEnable", "1"); iniDirty = true; }
		if(cfg.get("Race", "raceRubberbandEnable", "").empty() && cfg.get("SkyGfx", "raceRubberbandEnable", "").empty()){ cfg.set("Race", "raceRubberbandEnable", "1"); iniDirty = true; }
		if(cfg.get("Race", "raceRubberbandStrength", "").empty() && cfg.get("SkyGfx", "raceRubberbandStrength", "").empty()){ cfg.set("Race", "raceRubberbandStrength", "1.0"); iniDirty = true; }
		if(cfg.get("Race", "raceDataDir", "").empty() && cfg.get("SkyGfx", "raceDataDir", "").empty()){ cfg.set("Race", "raceDataDir", "\"race\""); iniDirty = true; }
		if(cfg.get("World", "worldAssetPackEnable", "").empty() && cfg.get("SkyGfx", "worldAssetPackEnable", "").empty()){ cfg.set("World", "worldAssetPackEnable", "0"); iniDirty = true; }
		if(cfg.get("World", "worldZoneEnable", "").empty() && cfg.get("SkyGfx", "worldZoneEnable", "").empty()){ cfg.set("World", "worldZoneEnable", "0"); iniDirty = true; }
		if(cfg.get("World", "betaRestoreEnable", "").empty() && cfg.get("SkyGfx", "betaRestoreEnable", "").empty()){ cfg.set("World", "betaRestoreEnable", "0"); iniDirty = true; }
		if(cfg.get("World", "worldDataDir", "").empty() && cfg.get("SkyGfx", "worldDataDir", "").empty()){ cfg.set("World", "worldDataDir", "\"asset_packs\""); iniDirty = true; }
		ADD_IF_MISSING("SkyGfx", "treeAlphaMipBoost", "1");	// Q28 default 1 = mip-compensated foliage cutout (0 restores pre-Q28)
		ADD_IF_MISSING("SkyGfx", "bldSplatTerrainOnly", "0");	// Q24 default 0 = today
		ADD_IF_MISSING("SkyGfx", "ededWindEnable", "0");	// Q43 default 0 = today
		// Texture pattern breakup (de-tile): absent-only, so an existing INI
		// keeps its own value; the read default above (ON / 0.65) applies
		// until this write persists it. Not preset-owned.
		ADD_IF_MISSING("SkyGfx", "textureDetile", "1");
		ADD_IF_MISSING("SkyGfx", "textureDetileStrength", "0.65");
		ADD_IF_MISSING("SkyGfx", "detailMapIntensity", "1.15");
		ADD_IF_MISSING("SkyGfx", "anisoLevel", "16");
		// Persist the EFFECTIVE post-migration grade value so the next
		// reload keeps the state (a migrated legacy key or ivTone override
		// is preserved; when no grade key existed the effective value equals
		// the IV pipe/filter family default read above).
		ADD_IF_MISSING("SkyGfx", "ivGradeEnable", c->ivGradeEnable ? "1" : "0");
		ADD_IF_MISSING("SkyGfx", "ivDesaturation", "0.15");
		ADD_IF_MISSING("SkyGfx", "ivGamma", "1.0");
		ADD_IF_MISSING("SkyGfx", "ivVignetteIntensity", "0.15");
		ADD_IF_MISSING("SkyGfx", "ivVignetteRadius", "0.70");
		ADD_IF_MISSING("SkyGfx", "ivVignetteContrast", "1.5");
		ADD_IF_MISSING("SkyGfx", "ivBloomIntensity", "0.05");
		ADD_IF_MISSING("SkyGfx", "ivExposure", "2.5");
		// ===== [GTAIV] legacy keys =====
		// Live aliases are consumed at load (fields normalised to -1), dead
		// keys stay stored. Persisting the fields round-trips both states.
		// Live aliases: the in-memory value is normalised to -1, so writing it
		// as [GTAIV] ivBuilding=-1 when the legacy key actually lives in
		// [SkyGfx] shadowed the [SkyGfx] fallback (iniGet2) on the next load
		// and undid the migration (migrated pipes were not rewritten either).
		// Only persist the normalised -1 when neither [GTAIV] nor its
		// [SkyGfx] fallback carries the key; otherwise the alias stays where
		// it is and re-migrates every load until the user saves.
		if(iniGet2(cfg, "GTAIV", "ivBuilding").empty())
			ADD_IF_MISSING("GTAIV", "ivBuilding", std::to_string(c->ivBuilding));
		if(iniGet2(cfg, "GTAIV", "ivVehicle").empty())
			ADD_IF_MISSING("GTAIV", "ivVehicle", std::to_string(c->ivVehicle));
		if(iniGet2(cfg, "GTAIV", "ivColorFilter").empty())
			ADD_IF_MISSING("GTAIV", "ivColorFilter", std::to_string(c->ivColorFilter));
		ADD_IF_MISSING("GTAIV", "ivWater", std::to_string(c->ivWater));
		if(iniGet2(cfg, "GTAIV", "ivTone").empty())
			ADD_IF_MISSING("GTAIV", "ivTone", std::to_string(c->ivTone));
		ADD_IF_MISSING("GTAIV", "ivShadows", std::to_string(c->ivShadows));
		ADD_IF_MISSING("GTAIV", "ivPeds", std::to_string(c->ivPeds));
		ADD_IF_MISSING("GTAIV", "ivWeather", std::to_string(c->ivWeather));
		ADD_IF_MISSING("SkyGfx", "ivGradeMask", std::to_string(c->ivGradeMask));
		ADD_IF_MISSING("SkyGfx", "forwardPlusEnable", "1");
		ADD_IF_MISSING("SkyGfx", "velocityBufferEnable", "1");
		ADD_IF_MISSING("SkyGfx", "normalBufferEnable", "1");
		ADD_IF_MISSING("SkyGfx", "pipeChainEnable", "0");
		ADD_IF_MISSING("SkyGfx", "pbrAmbientFloor", "0.0");
		ADD_IF_MISSING("SkyGfx", "pbrIblAmbientWeight", "0.5");
		ADD_IF_MISSING("SkyGfx", "tonemapBlackLift", "0.0");
		ADD_IF_MISSING("SkyGfx", "vehPrelightFallback", "0.15");
		ADD_IF_MISSING("SkyGfx", "vehEnvFallback", "1");
		ADD_IF_MISSING("SkyGfx", "vehEnvStrengthMode", "1");
		ADD_IF_MISSING("SkyGfx", "vehEnvMask", "1");
		ADD_IF_MISSING("SkyGfx", "vehWetEnv", "1");
		ADD_IF_MISSING("SkyGfx", "vehEnvGlint", "0.0");
		ADD_IF_MISSING("SkyGfx", "bldEnvReflect", "1");
		ADD_IF_MISSING("SkyGfx", "bldSkyReflect", "0.15");
		ADD_IF_MISSING("SkyGfx", "edgeSmooth", "0");
		ADD_IF_MISSING("SkyGfx", "edgeSmoothStrength", "1");

		// ===== Water pipe (procedural PBR water) =====
		ADD_IF_MISSING("SkyGfx", "waterParallaxEnable", "1");
		ADD_IF_MISSING("SkyGfx", "waterParallaxScale", "1.0");
		ADD_IF_MISSING("SkyGfx", "waterNormalStrength", "1.0");
		ADD_IF_MISSING("SkyGfx", "waterFresnelPower", "5.0");
		ADD_IF_MISSING("SkyGfx", "waterSpecularPower", "512.0");
		ADD_IF_MISSING("SkyGfx", "waterSpecularIntensity", "1.0");
		ADD_IF_MISSING("SkyGfx", "waterUnderwaterFog", "1.0");
		ADD_IF_MISSING("SkyGfx", "waterFoamThreshold", "0.6");
		ADD_IF_MISSING("SkyGfx", "waterFoamSoftness", "0.2");
		ADD_IF_MISSING("SkyGfx", "waterShallowR", "0.13");
		ADD_IF_MISSING("SkyGfx", "waterShallowG", "0.45");
		ADD_IF_MISSING("SkyGfx", "waterShallowB", "0.55");
		ADD_IF_MISSING("SkyGfx", "waterDeepR", "0.01");
		ADD_IF_MISSING("SkyGfx", "waterDeepG", "0.03");
		ADD_IF_MISSING("SkyGfx", "waterDeepB", "0.08");
		// Water rewrite knobs (Xbox/IV-style water)
		ADD_IF_MISSING("SkyGfx", "waterTileScale", "1.0");
		ADD_IF_MISSING("SkyGfx", "waterShoreFade", "2.0");
		ADD_IF_MISSING("SkyGfx", "waterTranslucency", "1.0");
		ADD_IF_MISSING("SkyGfx", "waterReflectionStrength", "0.55");
		ADD_IF_MISSING("SkyGfx", "waterUseTimecycle", "1");
		ADD_IF_MISSING("SkyGfx", "waterStyle", "Xbox");   // Xbox / IV / V
		ADD_IF_MISSING("SkyGfx", "waterQuality", "3");    // 0-3 Low..Ultra
		ADD_IF_MISSING("SkyGfx", "waterFresnelSplit", "1"); // 1=split (default), 0=legacy
		ADD_IF_MISSING("SkyGfx", "ambientNightClamp", "1");
		ADD_IF_MISSING("SkyGfx", "cloudsEnable", "1");    // cloud system master (default on)
		// PC quality-of-life fix toggles (PARITY-5)
		ADD_IF_MISSING("SkyGfx", "pointLightSpriteFix", "1");
		ADD_IF_MISSING("SkyGfx", "interiorAmbientFix", "1");
		ADD_IF_MISSING("SkyGfx", "cutsceneGlareFix", "1");
		// ===== [Effects] stack: purged (INI slimming) — no longer added =====

		// ===== [Shadows] settings surface (live keys; dead knobs purged) =====
		// Persist the EFFECTIVE value so the legacy-key migration
		// (shadowContractEnable/pedShadows/stencilShadows) survives the
		// first rewrite instead of being reset to a hardcoded default.
		ADD_IF_MISSING("Shadows", "shadowMode", std::to_string(c->shadowMode));
		ADD_IF_MISSING("Shadows", "shadowStyle", std::to_string(c->shadowStyle));
		ADD_IF_MISSING("Shadows", "clusterShadowTier", std::to_string(c->clusterShadowTier));
		ADD_IF_MISSING("Shadows", "shadowDarkness", std::to_string(c->shadowDarkness));
		ADD_IF_MISSING("Shadows", "shadowStencilVolumes", std::to_string(c->shadowStencilVolumes));
		ADD_IF_MISSING("Shadows", "shadowPed", std::to_string(c->shadowPed));
		ADD_IF_MISSING("Shadows", "shadowVehicle", std::to_string(c->shadowVehicle));
		ADD_IF_MISSING("Shadows", "shadowBiasModel", std::to_string(c->shadowBiasModel));
		ADD_IF_MISSING("Shadows", "shadowBiasLift", std::to_string(c->shadowBiasLift));
		ADD_IF_MISSING("Shadows", "shadowBiasSlope", std::to_string(c->shadowBiasSlope));

		// ===== Utility Noise Texture (global) =====
		ADD_IF_MISSING("General", "NoiseQuality", "0");	// 0=32, 1=128, 2=512, >=3=1024
	}
	
	// legacyFaithful effective overrides (in memory only; before the INI
	// write-back so the cfg built above is never polluted by override values).
	applyLegacyFaithfulOverrides(c);

	// Load-time resolved-precedence receipt (ONE line per readIniFile, never
	// per frame). Placed after the last writer of these four fields so it
	// reports the final effective state: pipeline map -> qualityPreset ->
	// explicit buildingPipe/vehiclePipe/colorFilter -> PBR/GTAIV filter force
	// -> ivGradeEnable/ivMode -> [GTAIV] alias block (runs AFTER the force;
	// ivColorFilter=0 can flip an explicit colorFilter=N back to PC) ->
	// legacyFaithful override. Existing [Config]/[Preset]/[PresetOwn]/
	// [IVMigrate] receipts above are unchanged.
	dbglog("[Config] resolved bp=%d vp=%d cf=%d grade=%d",
		c->buildingPipe, c->vehiclePipe, c->colorFilter, c->ivGradeEnable);

	// Write back only when something was actually added (linb::ini preserves
	// existing keys): a fully populated non-legacy INI is left untouched.
	// Legacy INIs are never rewritten unless brand new (iniDirty starts true).
	if(iniDirty && !writeIniAtomic(cfg, modulePath))
		dbglog("skygfx: INI write FAILED path=%s", modulePath);
	return iniExisted;
}

void
readIni(int n)
{
	char modulePath[MAX_PATH];
	DWORD mlen = GetModuleFileName(dllModule, modulePath, MAX_PATH);
	if(mlen == 0 || mlen >= MAX_PATH){
		dbglog("skygfx: readIni(%d) GetModuleFileName FAILED", n);
		return;
	}
	strncpy(asipath, modulePath, MAX_PATH - 1);
	asipath[MAX_PATH - 1] = '\0';	// strncpy does not terminate a full-length path
	char *p = strrchr(asipath, '\\');
	if (p) p[1] = '\0';

	size_t nLen = strlen(modulePath);
	// Extension rewrite below touches nLen-1..nLen-4 and (n>0) nLen..nLen+1:
	// bail out instead of writing outside the buffer on a short/full path.
	if(nLen < 4 || nLen + 1 >= MAX_PATH)
		return;
	Config *c;
	if(n > 0){
		if(n > 9)	// single-digit skygfxN.ini suffix, configs[10] (n-1 = 0..8)
			return;
		modulePath[nLen+1] = L'\0';
		modulePath[nLen] = L'i';
		modulePath[nLen-1] = L'n';
		modulePath[nLen-2] = L'i';
		modulePath[nLen-3] = L'.';
		modulePath[nLen-4] = n+'0';
		c = &configs[n-1];
	}else{
		modulePath[nLen-1] = L'i';
		modulePath[nLen-2] = L'n';
		modulePath[nLen-3] = L'i';
		c = &configs[n];
	}
	readIniFile(modulePath, c);
}

void
readInis(void)
{
	original_bRadiosity = CPostEffects::m_bRadiosity;
	if(numConfigs == 0)
		readIni(0);
	else
		for(int i = 1; i <= numConfigs; i++)
			readIni(i);
	refreshIni();
}

void
setConfig(void)
{
	if(currentConfig >= 0 && currentConfig < numConfigs){
		config = &configs[currentConfig];

		refreshIni();
	}
}

void
reloadAllInis(void)
{
	if(numConfigs == 0)
		readIni(0);
	else
		for(int i = 1; i <= numConfigs; i++)
			readIni(i);
	refreshIni();
}

// ============================================================
// [IniWatch] live INI hot-reload (mtime watcher).
//
// The active slot's INI is re-read while the game runs so skygfx.ini can
// be tweaked externally (fast amend workflow) without a restart. Design
// contract:
//  * Probe throttled to >= 2 s (GetTickCount, wrap-safe subtraction); the
//    probe is one GetFileAttributesExA - no parsing on the hot path.
//  * Reload only through the EXISTING entry point reloadAllInis()
//    (readIni -> readIniFile + refreshIni), the same path the menu's
//    "Reload settings" button and F11 use - so skipPresetOwned /
//    [PresetOverride], every load-time clamp and the shadow facade run
//    unchanged. Never writes the INI, never touches gta_sa.set.
//  * Change must be STABLE across one probe interval before it is applied
//    (two-phase: first sighting only records the mtime), so a mid-write
//    file from Save/menu writes is never parsed half-written.
//  * Read/stat failure = throttled warn + skip (no crash, no retry storm);
//    empty files (transient truncate) are skipped the same way.
//  * Bounded receipt once per applied change:
//      [IniWatch] reloaded path=... mtime=...
// ============================================================
// slot -> skygfx.ini / skygfxN.ini (defined in debugmenu_ui.cpp)
extern void IniPathForSlot(int slot, char *out, int outSize);

static DWORD s_iniWatchProbeTick = 0;	// last probe (0 = due)
static FILETIME s_iniWatchSeen;			// last observed mtime
static FILETIME s_iniWatchPending;		// changed mtime awaiting stability
static bool s_iniWatchPrimed = false;	// baseline captured
static bool s_iniWatchChanged = false;	// pending change waiting a stable probe

void
ConfigIniWatch_Tick(void)
{
	const DWORD now = GetTickCount();
	if(s_iniWatchProbeTick != 0 && (now - s_iniWatchProbeTick) < 2000u)
		return;					// >= 2 s between probes (DWORD wrap-safe)
	s_iniWatchProbeTick = now;

	char path[MAX_PATH];
	path[0] = '\0';
	__try {
		IniPathForSlot(currentConfig, path, (int)sizeof(path));
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		path[0] = '\0';
	}
	if(!path[0]){
		if(dbglog_throttle("iniwatch_path"))
			dbglog("[IniWatch] skip: no active INI path (currentConfig=%d)", currentConfig);
		return;
	}

	WIN32_FILE_ATTRIBUTE_DATA fad;
	memset(&fad, 0, sizeof(fad));
	if(!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)){
		if(dbglog_throttle("iniwatch_stat"))
			dbglog("[IniWatch] skip: cannot stat \"%s\" (err=%lu) - keeping current values",
			       path, (unsigned long)GetLastError());
		return;
	}
	if(fad.nFileSizeHigh == 0 && fad.nFileSizeLow == 0){
		if(dbglog_throttle("iniwatch_empty"))
			dbglog("[IniWatch] skip: \"%s\" is empty (transient write?) - keeping current values",
			       path);
		return;
	}

	if(!s_iniWatchPrimed){		// first probe: baseline only (boot load ran)
		s_iniWatchPrimed = true;
		s_iniWatchSeen = fad.ftLastWriteTime;
		return;
	}

	if(memcmp(&fad.ftLastWriteTime, &s_iniWatchSeen, sizeof(FILETIME)) != 0){
		// New mtime: record it and wait one probe interval so an in-flight
		// write (Save button / editor flush) settles before we parse.
		s_iniWatchSeen = fad.ftLastWriteTime;
		s_iniWatchPending = fad.ftLastWriteTime;
		s_iniWatchChanged = true;
		return;
	}
	if(!s_iniWatchChanged)
		return;					// unchanged: steady state, no work

	// Stable for >= 2 s: apply through the shared reload path.
	s_iniWatchChanged = false;
	bool ok = false;
	__try {
		reloadAllInis();
		ok = true;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	if(ok){
		ULARGE_INTEGER m;
		m.LowPart = s_iniWatchPending.dwLowDateTime;
		m.HighPart = s_iniWatchPending.dwHighDateTime;
		dbglog("[IniWatch] reloaded path=%s mtime=%llu",
		       path, (unsigned long long)m.QuadPart);
	}else if(dbglog_throttle("iniwatch_fail")){
		dbglog("[IniWatch] reload FAILED path=%s (exception) - keeping current values", path);
	}
}

bool
saveConfigTo(const char *path)
{
	if(!path || !config){
		dbglog("skygfx: saveConfigTo(NULL path=%p config=%p) ignored", (const void*)path, (const void*)config);
		return false;
	}
	DirtyIni cfg;
	bool existed = cfg.load_file(path);	// merge into existing file (preserves unknown keys/comments when present)
	cfg.dirty = !existed;	// no file loaded: every set below is a change

	Config *c = config;

	clampEnvSliderRanges(c);		// never persist out-of-range env values
	clampTonemapExposureRanges(c);	// never persist out-of-range tonemap exposure
	clampSsaoPower(c);				// never persist out-of-range SSAO gamma
	clampChromeParams(c);			// never persist out-of-range chrome params
	cfEnableHeal(c);				// never persist a silently-stomped colour-filter gate
	clampLegacyLevers(c);		// Q28/Q24/Q30/Q43: 0/1 levers

	// PRESET ROUND-TRIP: when gamePreset names a real preset, readIniFile
	// seeds its table columns on load (absent keys keep the preset value;
	// explicit modern-INI keys layer on top per skipPresetOwned). If the
	// live config has been edited away from the preset (menu row edit, pipe
	// change, hand tweak), persist gamePreset=CUSTOM (-1) so the edit is not
	// discarded by the preset on the next load. A config that still matches
	// its preset round-trips as the preset.
	if(c->preset >= 0 && c->preset < NUM_PRESETS){
		const char *div = PresetDivergentField(c);
		if(div){
			char tag[96];
			snprintf(tag, sizeof(tag), "preset_diverge_%d_%s", c->preset, div);
			if(dbglog_first(tag))
				dbglog("[Preset] save: %s(%d) diverged at %s -> gamePreset=CUSTOM",
					presetNames[c->preset], c->preset, div);
			c->preset = PRESET_CUSTOM;
		}
	}

	// Pipeline
	static const char* pipelineNames[] = {"PBR", "PS2", "Xbox", "Mobile", "GTAIV", "GTA5"};
	if(c->pipeline >= 0 && c->pipeline < 6)
		cfg.set("SkyGfx", "pipeline", pipelineNames[c->pipeline]);
	cfg.set("SkyGfx", "gta5Mode", std::to_string(c->gta5Mode));
	// Live quality preset: round-trips the load-time key the Forward+ tier
	// gate (SkygfxQualityTier) reads from the Config field at runtime.
	cfg.set("SkyGfx", "qualityPreset", std::to_string(c->qualityPresetLive));

	// Pipe overrides (written by readIni from INI)
	static const char* buildPipeNames[] = {"PS2", "Xbox", "GTAIV", "PBR"};
	if(c->buildingPipe >= 0 && c->buildingPipe < 4)
		cfg.set("SkyGfx", "buildingPipe", buildPipeNames[c->buildingPipe]);

	static const char* vehPipeNames[] = {"PS2", "PC", "Xbox", "Specular", "Mobile", "Neo", "Leeds", "VCS", "Env", "GTAIV", "Modern"};
	if(c->vehiclePipe >= 0 && c->vehiclePipe < 11)
		cfg.set("SkyGfx", "vehiclePipe", vehPipeNames[c->vehiclePipe]);

	static const char* colorFilterNames[] = {"None", "PS2", "PC", "Mobile", "III", "VC", "VCS", "GTAIV", "Modern"};
	if(c->colorFilter >= 0 && c->colorFilter < 9)
		cfg.set("SkyGfx", "colorFilter", colorFilterNames[c->colorFilter]);

	// tagsBuildingPipe: purged deprecated key (INI slimming) — the field
	// follows buildingPipe at load and is no longer written back.

	// Hotkeys (input bindings) — 0x-prefixed hex, the form readhex() parses.
	{
		char hk[16];
		snprintf(hk, sizeof(hk), "0x%X", c->keys[0]);
		cfg.set("SkyGfx", "keySwitch", hk);
		snprintf(hk, sizeof(hk), "0x%X", c->keys[1]);
		cfg.set("SkyGfx", "keyReload", hk);
	}

	// Pipeline switches
	cfg.set("SkyGfx", "ps2Modulate", std::to_string(c->ps2ModulateGlobal));
	cfg.set("SkyGfx", "dualPass", std::to_string(c->dualPassGlobal));
	cfg.set("SkyGfx", "detailMaps", std::to_string(c->detailMaps));
	cfg.set("SkyGfx", "stochasticTexturing", std::to_string(c->stochastic));
	cfg.set("SkyGfx", "ps2ModulateBuilding", std::to_string(c->ps2ModulateBuilding));
	cfg.set("SkyGfx", "dualPassBuilding", std::to_string(c->dualPassBuilding));
	cfg.set("SkyGfx", "bldEnvReflect", std::to_string(c->bldEnvReflect));
	cfg.set("SkyGfx", "bldSkyReflect", std::to_string(c->bldSkyReflect));
	cfg.set("SkyGfx", "edgeSmooth", std::to_string(c->edgeSmoothEnable));
	cfg.set("SkyGfx", "edgeSmoothStrength", std::to_string(c->edgeSmoothStrength));
	cfg.set("SkyGfx", "dualPassVehicle", std::to_string(c->dualPassVehicle));
	cfg.set("SkyGfx", "vehPBRLayers", std::to_string(c->vehPBRLayers));
	cfg.set("SkyGfx", "dualPassGrass", std::to_string(c->dualPassGrass));
	cfg.set("SkyGfx", "dualPassDefault", std::to_string(c->dualPassDefault));
	cfg.set("SkyGfx", "dualPassPed", std::to_string(c->dualPassPed));
	cfg.set("SkyGfx", "ps2ModulateGrass", std::to_string(c->ps2ModulateGrass));
	cfg.set("SkyGfx", "grassAddAmbient", std::to_string(c->grassAddAmbient));
	cfg.set("SkyGfx", "grassBackfaceCull", std::to_string(c->backfaceCull));
	cfg.set("SkyGfx", "grassFixPlacement", std::to_string(c->fixGrassPlacement));
	cfg.set("SkyGfx", "sunGlare", std::to_string(c->doglare));
	cfg.set("SkyGfx", "neoWaterDrops", std::to_string(c->neoWaterDrops));
	cfg.set("SkyGfx", "neoBloodDrops", std::to_string(c->neoBloodDrops));

	cfg.set("SkyGfx", "pedShadows", std::to_string(c->pedShadows));
	cfg.set("SkyGfx", "stencilShadows", std::to_string(c->stencilShadows));
	// [Shadows] live keys: written to the section readIniFile reads first,
	// so a user edit round-trips even when [SkyGfx] has an old key. The dead
	// knobs (shadowFilterQuality/shadowBlendMode/shadowDecalPass/shadowStatic)
	// are purged (INI slimming) and no longer written.
	cfg.set("Shadows", "shadowMode", std::to_string(c->shadowMode));
	cfg.set("Shadows", "shadowStyle", std::to_string(c->shadowStyle));
	cfg.set("Shadows", "clusterShadowTier", std::to_string(c->clusterShadowTier));
	cfg.set("Shadows", "shadowDarkness", std::to_string(c->shadowDarkness));
	cfg.set("Shadows", "shadowStencilVolumes", std::to_string(c->shadowStencilVolumes));
	cfg.set("Shadows", "shadowPed", std::to_string(c->shadowPed));
	cfg.set("Shadows", "shadowVehicle", std::to_string(c->shadowVehicle));
	cfg.set("Shadows", "shadowBiasModel", std::to_string(c->shadowBiasModel));
	cfg.set("Shadows", "shadowBiasLift", std::to_string(c->shadowBiasLift));
	cfg.set("Shadows", "shadowBiasSlope", std::to_string(c->shadowBiasSlope));
	cfg.set("SkyGfx", "lightningIlluminatesWorld", std::to_string(c->lightningIlluminatesWorld));
	cfg.set("SkyGfx", "doRadiosity", std::to_string(c->doRadiosity));

	// Radiosity
	static const char* radiosityNames[] = {"PS2", "Shader"};
	if(c->radiosity >= 0 && c->radiosity < 2)
		cfg.set("SkyGfx", "radiosity", radiosityNames[c->radiosity]);
	cfg.set("SkyGfx", "vcsTrails", std::to_string(c->vcsTrails));
	cfg.set("SkyGfx", "trailsLimit", std::to_string(c->trailsLimit));
	cfg.set("SkyGfx", "trailsIntensity", std::to_string(c->trailsIntensity));
	cfg.set("SkyGfx", "trailsResolution", std::to_string(c->trailsResolution));
	cfg.set("SkyGfx", "radiosityFilterPasses", std::to_string(c->radiosityFilterPasses));
	cfg.set("SkyGfx", "radiosityRenderPasses", std::to_string(c->radiosityRenderPasses));
	cfg.set("SkyGfx", "radiosityIntensity", std::to_string(c->radiosityIntensity));

	// Shininess
	cfg.set("SkyGfx", "leedsShininessMult", std::to_string(c->leedsShininessMult));
	cfg.set("SkyGfx", "neoShininessMult", std::to_string(c->neoShininessMult));
	cfg.set("SkyGfx", "neoSpecularityMult", std::to_string(c->neoSpecularityMult));
	cfg.set("SkyGfx", "envShininessMult", std::to_string(c->envShininessMult));
	cfg.set("SkyGfx", "envSpecularityMult", std::to_string(c->envSpecularityMult));
	cfg.set("SkyGfx", "envPower", std::to_string(c->envPower));
	cfg.set("SkyGfx", "envFresnel", std::to_string(c->envFresnel));
	cfg.set("SkyGfx", "vehEnvIntensity", std::to_string(c->vehEnvIntensity));
	cfg.set("SkyGfx", "vehChromeEnvThreshold", std::to_string(c->vehChromeEnvThreshold));
	cfg.set("SkyGfx", "vehAutoChrome", std::to_string(c->vehAutoChrome));
	cfg.set("SkyGfx", "chromeF0", std::to_string(c->chromeF0));
	cfg.set("SkyGfx", "chromeGloss", std::to_string(c->chromeGloss));
	cfg.set("SkyGfx", "chromeMetallic", std::to_string(c->chromeMetallic));
	cfg.set("SkyGfx", "chromeEnvBoost", std::to_string(c->chromeEnvBoost));
	cfg.set("SkyGfx", "chromeClearcoat", std::to_string(c->chromeClearcoat));
	// R6 reflection model (state lives in vehiclePipe.cpp; getters above):
	// preset name + the hidden override mask in the exact hex form
	// readIniFile parses back. Mirrors the waterStyle/waterOverrides pair.
	{
		static const char* reflectionModeNames[] = {"Off", "Specular", "Balanced", "Full"};
		int reflMode = vehiclePipe_getReflectionMode();
		if(reflMode >= 0 && reflMode < 4)
			cfg.set("SkyGfx", "reflectionMode", reflectionModeNames[reflMode]);
		char reflHex[16];
		snprintf(reflHex, sizeof(reflHex), "0x%X", vehiclePipe_getReflectionOverrideMask());
		cfg.set("SkyGfx", "reflectionOverrides", reflHex);
	}
	cfg.set("SkyGfx", "tonemapAutoExposure", std::to_string(c->tonemapAutoExposure));
	cfg.set("SkyGfx", "tonemapAdaptSpeed", std::to_string(c->tonemapAdaptSpeed));
	cfg.set("SkyGfx", "tonemapKeyStrength", std::to_string(c->tonemapKeyStrength));
	cfg.set("SkyGfx", "tonemapMinExposure", std::to_string(c->tonemapMinExposure));
	cfg.set("SkyGfx", "tonemapMaxExposure", std::to_string(c->tonemapMaxExposure));
	cfg.set("SkyGfx", "tonemapCurveLows", std::to_string(c->tonemapCurveLows));
	cfg.set("SkyGfx", "tonemapCurveHighs", std::to_string(c->tonemapCurveHighs));
	cfg.set("SkyGfx", "tonemapCurveMid", std::to_string(c->tonemapCurveMid));
	cfg.set("SkyGfx", "envMapSize", std::to_string(c->envMapSize));
	cfg.set("SkyGfx", "envMapFarClipMult", std::to_string(c->envMapFarClipMult));
	// envMapUseLODs purged (dead key, INI slimming) — no longer written.

	// Normal mapping (live: normalMapEnable only; intensity/player-only purged)
	cfg.set("SkyGfx", "normalMapEnable", std::to_string(c->normalMapEnable));

	// Dual-pass thresholds
	cfg.set("SkyGfx", "zwriteThreshold", std::to_string(c->zwriteThreshold));
	cfg.set("SkyGfx", "zwriteThresholdGrass", std::to_string(c->zwriteThresholdGrass));
	cfg.set("SkyGfx", "zwriteThresholdPed", std::to_string(c->zwriteThresholdPed));

	// Corona/sun
	cfg.set("SkyGfx", "coronaZtest", std::to_string(c->coronaZtest));
	cfg.set("SkyGfx", "sunCoronaIntensity", std::to_string(c->sunCoronaIntensity));
	cfg.set("SkyGfx", "sunCoreIntensity", std::to_string(c->sunCoreIntensity));
	cfg.set("SkyGfx", "sunStreakIntensity", std::to_string(c->sunStreakIntensity));
	cfg.set("SkyGfx", "sunStreakSize", std::to_string(c->sunStreakSize));

	// YCbCr
	cfg.set("SkyGfx", "YCbCrCorrection", std::to_string(c->bYCbCrFilter));
	cfg.set("SkyGfx", "lumaScale", std::to_string(c->lumaScale));
	cfg.set("SkyGfx", "lumaOffset", std::to_string(c->lumaOffset));
	cfg.set("SkyGfx", "CbScale", std::to_string(c->cbScale));
	cfg.set("SkyGfx", "CbOffset", std::to_string(c->cbOffset));
	cfg.set("SkyGfx", "CrScale", std::to_string(c->crScale));
	cfg.set("SkyGfx", "CrOffset", std::to_string(c->crOffset));

	// SSAO
	cfg.set("SkyGfx", "ssaoEnable", std::to_string(c->ssaoEnable));
	cfg.set("SkyGfx", "ssaoRadius", std::to_string(c->ssaoRadius));
	cfg.set("SkyGfx", "ssaoPower", std::to_string(c->ssaoPower));
	cfg.set("SkyGfx", "ssaoSampleCount", std::to_string(c->ssaoSampleCount));

	// SSAO overhaul
	cfg.set("SkyGfx", "ssaoTemporalEnable", std::to_string(c->ssaoTemporalEnable));
	cfg.set("SkyGfx", "ssaoTemporalBlend", std::to_string(c->ssaoTemporalBlend));
	cfg.set("SkyGfx", "ssaoBlurPasses", std::to_string(c->ssaoBlurPasses));
	cfg.set("SkyGfx", "ssaoBlurRadius", std::to_string(c->ssaoBlurRadius));
	cfg.set("SkyGfx", "ssaoDepthThreshold", std::to_string(c->ssaoDepthThreshold));
	cfg.set("SkyGfx", "depthPrepassEnable", std::to_string(c->depthPrepassEnable));
	// SSAO lighting-aware integration (2026-12-31)
	cfg.set("SkyGfx", "ssaoIntensity", std::to_string(c->ssaoIntensity));
	cfg.set("SkyGfx", "ssaoBias", std::to_string(c->ssaoBias));
	cfg.set("SkyGfx", "ssaoLightGate", std::to_string(c->ssaoLightGate));
	cfg.set("SkyGfx", "ssaoFadeStart", std::to_string(c->ssaoFadeStart));
	cfg.set("SkyGfx", "ssaoFadeEnd", std::to_string(c->ssaoFadeEnd));
	cfg.set("SkyGfx", "ssaoDebugView", std::to_string(c->ssaoDebugView));

	// SMAA — single toggle
	cfg.set("SkyGfx", "smaaEnable", std::to_string(c->smaaEnable));

	// Motion blur
	cfg.set("SkyGfx", "motionBlurEnable", std::to_string(c->motionBlurEnable));
	cfg.set("SkyGfx", "motionBlurStrength", std::to_string(c->motionBlurStrength));
	cfg.set("SkyGfx", "motionBlurRadial", std::to_string(c->motionBlurRadial));
	cfg.set("SkyGfx", "motionBlurSpeedFactor", std::to_string(c->motionBlurSpeedFactor));
	cfg.set("SkyGfx", "motionBlurCameraAware", std::to_string(c->motionBlurCameraAware));

	// SSS post-process
	cfg.set("SkyGfx", "sssPostProcessEnable", std::to_string(c->sssPostProcessEnable));
	cfg.set("SkyGfx", "sssPostProcessStrength", std::to_string(c->sssPostProcessStrength));
	cfg.set("SkyGfx", "sssPostProcessRadius", std::to_string(c->sssPostProcessRadius));
	// sssPostProcessThreshold: retired - no longer written (see readIni).
	// cfg.set("SkyGfx", "sssPostProcessThreshold", std::to_string(c->sssPostProcessThreshold));
	cfg.set("SkyGfx", "sssAmbientBoost", std::to_string(c->sssAmbientBoost));

	// Skin enhancement (live: skinEnhanceEnable + skinSSSStrength)
	cfg.set("SkyGfx", "skinEnhanceEnable", std::to_string(c->skinEnhanceEnable));
	cfg.set("SkyGfx", "skinSSSStrength", std::to_string(c->skinSSSStrength));
	// Purged dead sub-keys (INI slimming, docs/reports/ini-slimming.md):
	// skinWrapFactor/skinSpecular*, hairEnhanceEnable/hairAnisotropic*/
	// hairSSSStrength and the vegetation enhancement keys are accepted-and-
	// ignored at load and no longer written.

	// GTA IV grade (the legacy key is no longer written; never deleted from
	// an existing user INI - the new key wins on reload)
	cfg.set("SkyGfx", "ivGradeEnable", std::to_string(c->ivGradeEnable));
	cfg.set("SkyGfx", "ivDesaturation", std::to_string(c->ivDesaturation));
	cfg.set("SkyGfx", "ivGamma", std::to_string(c->ivGamma));
	cfg.set("SkyGfx", "ivVignetteIntensity", std::to_string(c->ivVignetteIntensity));
	cfg.set("SkyGfx", "ivVignetteRadius", std::to_string(c->ivVignetteRadius));
	cfg.set("SkyGfx", "ivVignetteContrast", std::to_string(c->ivVignetteContrast));
	cfg.set("SkyGfx", "ivBloomIntensity", std::to_string(c->ivBloomIntensity));
	cfg.set("SkyGfx", "ivExposure", std::to_string(c->ivExposure));
	// [GTAIV] keys: purged (INI slimming, docs/reports/ini-slimming.md).
	// The four live aliases keep their load-time migration (old INIs still
	// map ivBuilding/ivVehicle/ivColorFilter/ivTone) and the four dead keys
	// stay accepted-and-ignored; none is written back any more, so a slim
	// INI never regrows a [GTAIV] section. Existing user lines survive via
	// the merge-on-save writer.
	cfg.set("SkyGfx", "ivGradeMask", std::to_string(c->ivGradeMask));

	// Atmospheric: Height Fog
	cfg.set("SkyGfx", "heightFogEnable", std::to_string(c->heightFogEnable));
	cfg.set("SkyGfx", "heightFogDensity", std::to_string(c->heightFogDensity));
	cfg.set("SkyGfx", "heightFogHeightFalloff", std::to_string(c->heightFogHeightFalloff));
	cfg.set("SkyGfx", "heightFogStartHeight", std::to_string(c->heightFogStartHeight));
	cfg.set("SkyGfx", "heightFogR", std::to_string(c->heightFogR));
	cfg.set("SkyGfx", "heightFogG", std::to_string(c->heightFogG));
	cfg.set("SkyGfx", "heightFogB", std::to_string(c->heightFogB));
	cfg.set("SkyGfx", "heightFogTimecycleScale", std::to_string(c->heightFogTimecycleScale));

	// Atmospheric: God Rays
	cfg.set("SkyGfx", "godRaysEnable", std::to_string(c->godRaysEnable));
	cfg.set("SkyGfx", "godRaysExposure", std::to_string(c->godRaysExposure));
	cfg.set("SkyGfx", "godRaysDecay", std::to_string(c->godRaysDecay));
	cfg.set("SkyGfx", "godRaysDensity", std::to_string(c->godRaysDensity));
	cfg.set("SkyGfx", "godRaysWeight", std::to_string(c->godRaysWeight));
	cfg.set("SkyGfx", "godRaysNumSamples", std::to_string(c->godRaysNumSamples));

	// Velocity buffer
	cfg.set("SkyGfx", "velocityBufferEnable", std::to_string(c->velocityBufferEnable));

	// Forward+ tiled lighting
	cfg.set("SkyGfx", "forwardPlusEnable", std::to_string(c->forwardPlusEnable));

	// Normal buffer
	cfg.set("SkyGfx", "normalBufferEnable", std::to_string(c->normalBufferEnable));
	// normalBufferOffset / normalBufferScale: retired - no longer written.
	// Existing user values stay in their INI untouched.

	// Pipe chain
	cfg.set("SkyGfx", "pipeChainEnable", std::to_string(c->pipeChainEnable));
	cfg.set("SkyGfx", "pipeChainIntensity", std::to_string(c->pipeChainIntensity));

	// Water pipe (procedural PBR water)
	cfg.set("SkyGfx", "waterParallaxEnable", std::to_string(c->waterParallaxEnable));
	cfg.set("SkyGfx", "waterParallaxScale", std::to_string(c->waterParallaxScale));
	cfg.set("SkyGfx", "waterNormalStrength", std::to_string(c->waterNormalStrength));
	cfg.set("SkyGfx", "waterFresnelPower", std::to_string(c->waterFresnelPower));
	cfg.set("SkyGfx", "waterSpecularPower", std::to_string(c->waterSpecularPower));
	cfg.set("SkyGfx", "waterSpecularIntensity", std::to_string(c->waterSpecularIntensity));
	cfg.set("SkyGfx", "waterUnderwaterFog", std::to_string(c->waterUnderwaterFog));
	cfg.set("SkyGfx", "waterFoamThreshold", std::to_string(c->waterFoamThreshold));
	cfg.set("SkyGfx", "waterFoamSoftness", std::to_string(c->waterFoamSoftness));
	cfg.set("SkyGfx", "waterShallowR", std::to_string(c->waterShallowR));
	cfg.set("SkyGfx", "waterShallowG", std::to_string(c->waterShallowG));
	cfg.set("SkyGfx", "waterShallowB", std::to_string(c->waterShallowB));
	cfg.set("SkyGfx", "waterDeepR", std::to_string(c->waterDeepR));
	cfg.set("SkyGfx", "waterDeepG", std::to_string(c->waterDeepG));
	cfg.set("SkyGfx", "waterDeepB", std::to_string(c->waterDeepB));
	// Water rewrite knobs (Xbox/IV-style water)
	cfg.set("SkyGfx", "waterTileScale", std::to_string(c->waterTileScale));
	cfg.set("SkyGfx", "waterShoreFade", std::to_string(c->waterShoreFade));
	cfg.set("SkyGfx", "waterTranslucency", std::to_string(c->waterTranslucency));
	cfg.set("SkyGfx", "waterReflectionStrength", std::to_string(c->waterReflectionStrength));
	cfg.set("SkyGfx", "waterUseTimecycle", std::to_string(c->waterUseTimecycle));
	// Water style/quality + composite gates
	static const char* waterStyleNames[] = {"Xbox", "IV", "V"};
	if(c->waterStyle >= 0 && c->waterStyle < 3)
		cfg.set("SkyGfx", "waterStyle", waterStyleNames[c->waterStyle]);
	cfg.set("SkyGfx", "waterQuality", std::to_string(c->waterQuality));
	// Gerstner wave displacement (Water_VS c11) — parsed in readIniFile, so
	// Save INI must write them back or user values are discarded.
	cfg.set("SkyGfx", "waterWaveHeight", std::to_string(c->waterWaveHeight));
	cfg.set("SkyGfx", "waterWaveScale", std::to_string(c->waterWaveScale));
	cfg.set("SkyGfx", "waterWaveSpeed", std::to_string(c->waterWaveSpeed));
	cfg.set("SkyGfx", "waterWaveLength", std::to_string(c->waterWaveLength));
	cfg.set("SkyGfx", "waterWaveRate", std::to_string(c->waterWaveRate));
	cfg.set("SkyGfx", "waterFresnelSplit", std::to_string(g_waterFresnelSplit));	// global in waterPipe.cpp
	// Water-modes unification, step 2: the hidden override mask AND values,
	// `<hex mask>[:<v>,<v>,...]` - the exact form readIniFile parses back
	// (values in ascending field-bit order, one per set bit). A zero mask
	// stays `0x0` with no value list. Deliberately uncommented/hidden.
	{
		char ovrMask[16];
		snprintf(ovrMask, sizeof(ovrMask), "0x%X", c->waterOverrides.mask);
		std::string ovr = ovrMask;
		bool first = true;
		for(uint32_t f = 0; f < (uint32_t)WATER_FIELD_COUNT; f++){
			if(!(c->waterOverrides.mask & (1u << f)))
				continue;
			char val[32];
			snprintf(val, sizeof(val), "%.9g",
				WaterOverrideValue(c->waterOverrides, (WaterProfileField)f));
			ovr += first ? ":" : ",";
			ovr += val;
			first = false;
		}
		cfg.set("SkyGfx", "waterOverrides", ovr);
	}
	cfg.set("SkyGfx", "waterReflectionMix", std::to_string(c->waterReflectionMix));
	cfg.set("SkyGfx", "waterShoreFoam", std::to_string(c->waterShoreFoam));
	cfg.set("SkyGfx", "waterBodyClassify", std::to_string(c->waterBodyClassify));
	cfg.set("SkyGfx", "waterRefractionValid", std::to_string(c->waterRefractionValid));
	cfg.set("SkyGfx", "waterCaustics", std::to_string(c->waterCaustics));
	cfg.set("SkyGfx", "waterSss", std::to_string(c->waterSss));
	cfg.set("SkyGfx", "waterVolume", std::to_string(c->waterVolume));

	// Debug toggles
	cfg.set("SkyGfx", "colorFilterEnable", std::to_string(c->colorFilterEnable));
	cfg.set("SkyGfx", "radiosityEnable", std::to_string(c->radiosityEnable));
	cfg.set("SkyGfx", "radiosityAO", std::to_string(c->radiosityAO));
	cfg.set("SkyGfx", "radiosityAOStrength", std::to_string(c->radiosityAOStrength));
	cfg.set("SkyGfx", "grainEnable", std::to_string(c->grainEnable));
	// postfxDumpDebug purged (diagnostic switch, INI slimming) — no longer written.

	// Blur offsets
	cfg.set("SkyGfx", "blurLeft", std::to_string(c->offLeft));
	cfg.set("SkyGfx", "blurTop", std::to_string(c->offTop));
	cfg.set("SkyGfx", "blurRight", std::to_string(c->offRight));
	cfg.set("SkyGfx", "blurBottom", std::to_string(c->offBottom));

	// Timecycle
	cfg.set("SkyGfx", "usePCTimecyc", std::to_string(c->usePCTimecyc));

	// rgb multipliers
	cfg.set("SkyGfx", "rgb1Mult", std::to_string(c->rgb1Mult));
	cfg.set("SkyGfx", "rgb2Mult", std::to_string(c->rgb2Mult));

	cfg.set("SkyGfx", "pbrAmbientFloor", std::to_string(c->pbrAmbientFloor));
	cfg.set("SkyGfx", "pbrIblAmbientWeight", std::to_string(c->pbrIblAmbientWeight));
	cfg.set("SkyGfx", "tonemapBlackLift", std::to_string(c->tonemapBlackLift));
	cfg.set("SkyGfx", "vehPrelightFallback", std::to_string(c->vehPrelightFallback));
	cfg.set("SkyGfx", "vehEnvFallback", std::to_string(c->vehEnvFallback));
	cfg.set("SkyGfx", "vehEnvStrengthMode", std::to_string(c->vehEnvStrengthMode));
	cfg.set("SkyGfx", "vehEnvMask", std::to_string(c->vehEnvMask));
	cfg.set("SkyGfx", "vehWetEnv", std::to_string(c->vehWetEnv));
	cfg.set("SkyGfx", "vehEnvGlint", std::to_string(c->vehEnvGlint));
	{
		static const char *vehStyleNames[] = { "auto", "ps2", "xbox", "vc", "sa_classic", "modern",
		                                       "mcla", "gtaiv", "gtav", "gta6" };
		cfg.set("SkyGfx", "vehicleStyle", vehStyleNames[(c->vehicleStyle >= 0 && c->vehicleStyle <= 9) ? c->vehicleStyle : 0]);
	}
	cfg.set("SkyGfx", "vehGlassOpacity", std::to_string(c->vehGlassOpacity));
	cfg.set("SkyGfx", "vehGlassFresnel", std::to_string(c->vehGlassFresnel));
	cfg.set("SkyGfx", "vehCabinLight", std::to_string(c->vehCabinLight));
	cfg.set("SkyGfx", "vehMatteThreshold", std::to_string(c->vehMatteThreshold));
	cfg.set("SkyGfx", "vehWheelClipAlpha", std::to_string(c->vehWheelClipAlpha));
	cfg.set("SkyGfx", "vehRimLight", std::to_string(c->vehRimLight));
	cfg.set("SkyGfx", "vehPaintClearcoat", std::to_string(c->vehPaintClearcoat));
	cfg.set("SkyGfx", "vehChromeTexDetail", std::to_string(c->vehChromeTexDetail));
	cfg.set("SkyGfx", "vehChromeRoughness", std::to_string(c->vehChromeRoughness));
	cfg.set("SkyGfx", "ambientNightClamp", std::to_string(c->ambientNightClamp));
	cfg.set("SkyGfx", "legacyCompat", std::to_string(c->legacyCompat));
	// Cloud system master + style (2026-12-31 unification). The fix-node keys
	// (cloudRenderFix + the six cloud*Fix sub-fixes) are accepted-and-ignored
	// and deliberately NOT written any more — an old INI keeps them in the
	// file (silent, ignored) until the menu-lane row removal lands.
	// Clamped identically to the read.
	cfg.set("SkyGfx", "cloudsEnable", c->cloudsEnable ? "1" : "0");
	cfg.set("SkyGfx", "cloudStyle", std::to_string(clampInt(c->cloudStyle, 0, 2)));
	cfg.set("SkyGfx", "cloudBlend", std::to_string(clampFloat(c->cloudBlend, 0.0f, 1.0f)));
	// Startup-only globals (no Config field) - saved so the menu's Save INI
	// covers every key readIniFile consumes.
	cfg.set("SkyGfx", "disableClouds", disableClouds ? "1" : "0");
	cfg.set("SkyGfx", "transparentLockon", std::to_string(transparentLockon));
	// Purged fix/debug keys (INI slimming, docs/reports/ini-slimming.md):
	// disableGamma, fixPcCarLight, privateHooks, forceWindShader, fixShadows,
	// fixShadowDecalBias, fixShadowNearPlane, explicitBuildingPipe are
	// accepted-and-ignored at load and no longer written.
	// [General] global utility-noise resolution (g_noiseQuality, menu row)
	cfg.set("General", "NoiseQuality", std::to_string(g_noiseQuality));

	// Round-trip additions: menu-mutated keys that were previously never saved.
	// Written in the KEYWORD form ps2pcMap parses on load ("PS2"/"PC") — the
	// old decimal "0"/"1" missed both entries and collapsed to the default.
	cfg.set("SkyGfx", "infraredVision", c->infraredVision == 0 ? "PS2" : "PC");
	cfg.set("SkyGfx", "nightVision", c->nightVision == 0 ? "PS2" : "PC");
	cfg.set("SkyGfx", "grainFilter", c->grainFilter == 0 ? "PS2" : "PC");
	cfg.set("SkyGfx", "sssEnable", std::to_string(c->sssEnable));
	cfg.set("SkyGfx", "gamePreset", std::to_string(c->preset));	// Style combo display

	// ===== Backported config surface (debug-menu port) =====
	// Keys read through iniGet2() are written back to the SAME section they
	// are read from first: a leftover value in [Ped]/[Core]/[Effects] wins
	// over [SkyGfx] on reload, so saving only [SkyGfx] discarded the edit.
	cfg.set("Ped", "ambientFloor", std::to_string(c->ambientFloor));
	cfg.set("Ped", "ambientClampEnable", std::to_string(c->ambientClampEnable));
	cfg.set("Ped", "ambientMult", std::to_string(c->ambientMult));
	cfg.set("Ped", "transparencyEnable", std::to_string(c->transparencyEnable));
	cfg.set("SkyGfx", "pedCullMode", std::to_string(c->pedCullMode));
	// Purged fix/diagnostic keys (INI slimming, docs/reports/ini-slimming.md):
	// pedOpaqueContract, pedAlphaTestEnable, pedTexResync, moonMaskAlpha,
	// skidmarkAlphaFix, diagLevel, texAlphaClassify, the [Effects] stack,
	// stateBaselineEnable, defaultCbShaderHygiene, spriteStateShield,
	// coronaBlendShield, spriteFlushShield, effectsAlphaBlock, camRasterRepair
	// and shadowContractEnable are accepted-and-ignored at load, not written.
	cfg.set("SkyGfx", "sunShadowEnable", std::to_string(c->sunShadowEnable));
	cfg.set("SkyGfx", "legacyFaithful", std::to_string(c->legacyFaithful));
	// UI skin/layer switch (IV-layer baseline)
	clampUiSkinConfig(c);
	cfg.set("SkyGfx", "customSkinning", std::to_string(c->customSkinning));
	{
		char presetBuf[24];
		snprintf(presetBuf, sizeof(presetBuf), "\"%s\"", (c->uiPreset[0] != '\0') ? c->uiPreset : "SA");
		cfg.set("SkyGfx", "ui_preset", presetBuf);
	}
	cfg.set("SkyGfx", "ui_radar_square",  std::to_string(c->uiRadarSquare));
	cfg.set("SkyGfx", "ui_radar_overlay", std::to_string(c->uiRadarOverlay));
	cfg.set("SkyGfx", "ui_radar_compass", std::to_string(c->uiRadarCompass));
	// [Race] / [World] (R03) — clamp + sanitise, then persist (quoted dirs).
	clampRaceWorldConfig(c);
	cfg.set("Race", "raceEnable", std::to_string(c->raceEnable));
	cfg.set("Race", "raceUnlockMode", std::to_string(c->raceUnlockMode));
	cfg.set("Race", "raceHudEnable", std::to_string(c->raceHudEnable));
	cfg.set("Race", "raceRouteLineEnable", std::to_string(c->raceRouteLineEnable));
	cfg.set("Race", "raceUnits", std::to_string(c->raceUnits));
	cfg.set("Race", "raceDifficulty", std::to_string(c->raceDifficulty));
	cfg.set("Race", "raceOpponentsEnable", std::to_string(c->raceOpponentsEnable));
	cfg.set("Race", "raceRubberbandEnable", std::to_string(c->raceRubberbandEnable));
	cfg.set("Race", "raceRubberbandStrength", std::to_string(c->raceRubberbandStrength));
	{
		char dirBuf[64]; char quoted[80];
		sanitizeRaceWorldDirName(c->raceDataDir, "race", dirBuf);
		snprintf(quoted, sizeof(quoted), "\"%s\"", dirBuf);
		cfg.set("Race", "raceDataDir", quoted);
	}
	// raceProgress / raceGateDebug purged (dead + debug keys, INI slimming).
	cfg.set("World", "worldAssetPackEnable", std::to_string(c->worldAssetPackEnable));
	cfg.set("World", "worldZoneEnable", std::to_string(c->worldZoneEnable));
	cfg.set("World", "betaRestoreEnable", std::to_string(c->betaRestoreEnable));
	{
		char dirBuf[64]; char quoted[80];
		sanitizeRaceWorldDirName(c->worldDataDir, "asset_packs", dirBuf);
		snprintf(quoted, sizeof(quoted), "\"%s\"", dirBuf);
		cfg.set("World", "worldDataDir", quoted);
	}
	cfg.set("SkyGfx", "pipeChainReflEnable", std::to_string(c->pipeChainReflEnable));
	cfg.set("SkyGfx", "reflectionMsaaLevel", std::to_string(c->reflectionMsaaLevel));
	// buildingPBRWetGGX / mirrorDistortionFix / rwFixesEnable: purged fix keys
	// (INI slimming) — baked at load, no longer written.
	cfg.set("SkyGfx", "pointLightSpriteFix", std::to_string(c->pointLightSpriteFix));
	cfg.set("SkyGfx", "interiorAmbientFix", std::to_string(c->interiorAmbientFix));
	cfg.set("SkyGfx", "cutsceneGlareFix", std::to_string(c->cutsceneGlareFix));
	cfg.set("SkyGfx", "gpuParticlesEnable", std::to_string(c->gpuParticlesEnable));
	// grassInstancing purged (dead key, INI slimming) — no longer written.
	cfg.set("SkyGfx", "treeFx", std::to_string(c->treeFx));
	cfg.set("SkyGfx", "treeAlphaMipBoost", std::to_string(c->treeAlphaMipBoost));
	cfg.set("SkyGfx", "bldSplatTerrainOnly", std::to_string(c->bldSplatTerrainOnly));
	// bldTacOpaqueAlphaGuard purged (baked ON at load, INI slimming).
	cfg.set("SkyGfx", "ededWindEnable", std::to_string(c->ededWindEnable));
	cfg.set("SkyGfx", "treeWind", std::to_string(c->treeWind));
	// forwardPlusDebug / profilerEnable / profilerGpuTimers purged (debug &
	// diagnostic switches, INI slimming) — baked OFF, no longer written.
	cfg.set("SkyGfx", "dofEnable", std::to_string(c->dofEnable));
	cfg.set("SkyGfx", "dofFocusDistance", std::to_string(c->dofFocusDistance));
	cfg.set("SkyGfx", "dofFocusRange", std::to_string(c->dofFocusRange));
	cfg.set("SkyGfx", "dofBokehRadius", std::to_string(c->dofBokehRadius));
	cfg.set("SkyGfx", "dofMaxBlur", std::to_string(c->dofMaxBlur));
	cfg.set("SkyGfx", "tonemapOperator", std::to_string(c->tonemapOperator));
	cfg.set("SkyGfx", "chromaSaturation", std::to_string(c->chromaSaturation));
	cfg.set("SkyGfx", "chromaContrast", std::to_string(c->chromaContrast));
	cfg.set("SkyGfx", "bloomEnable", std::to_string(c->bloomEnable));
	cfg.set("SkyGfx", "bloomQuality", std::to_string(c->bloomQuality));
	cfg.set("SkyGfx", "bloomThreshold", std::to_string(c->bloomThreshold));
	cfg.set("SkyGfx", "bloomIntensity", std::to_string(c->bloomIntensity));
	cfg.set("SkyGfx", "sunShaftsEnable", std::to_string(c->sunShaftsEnable));
	cfg.set("SkyGfx", "sunShaftsDensity", std::to_string(c->sunShaftsDensity));
	cfg.set("SkyGfx", "sunShaftsDecay", std::to_string(c->sunShaftsDecay));
	cfg.set("SkyGfx", "fxaaEnable", std::to_string(c->fxaaEnable));
	cfg.set("SkyGfx", "grainIntensity", std::to_string(c->grainIntensity));
	cfg.set("SkyGfx", "caIntensity", std::to_string(c->caIntensity));
	// noiseDetail is the canonical name (legacy stochasticTexturing is written
	// above; `stochastic` is a read-only fallback and is not persisted).
	cfg.set("SkyGfx", "noiseDetail", std::to_string(c->noiseDetail));
	// Texture pattern breakup (de-tile): clamp + persist both keys (live INI,
	// never preset-owned).
	clampDetileConfig(c);
	cfg.set("SkyGfx", "textureDetile", std::to_string(c->textureDetile));
	cfg.set("SkyGfx", "textureDetileStrength", std::to_string(c->textureDetileStrength));
	clampDetailMapIntensity(c);
	cfg.set("SkyGfx", "detailMapIntensity", std::to_string(c->detailMapIntensity));
	clampAnisoLevel(c);
	cfg.set("SkyGfx", "anisoLevel", std::to_string(c->anisoLevel));

	// Deliberately NOT written back:
	// - qualityPreset: load-time selector that seeds defaults before the
	//   per-key reads; no Config field holds it (c->preset is the unrelated
	//   game-style combo), and persisting it would re-apply the preset over
	//   absent keys on the next load.
	// - stochastic: legacy alias of noiseDetail, read only as last-resort
	//   fallback (noiseDetail / stochasticTexturing are the saved names).

	bool ok = true;
	if(cfg.dirty){
		ok = writeIniAtomic(cfg, path);
		if(dbglog_throttle("cfg_save"))
			dbglog("skygfx: saveConfig %s path=%s", ok ? "ok" : "FAIL", path);
	}else if(dbglog_throttle("cfg_save")){
		dbglog("skygfx: saveConfig skipped (unchanged) path=%s", path);
	}
	return ok;
}

void
saveConfig(void)
{
	char modulePath[MAX_PATH];
	DWORD mlen = GetModuleFileName(dllModule, modulePath, MAX_PATH);
	if(mlen == 0 || mlen >= MAX_PATH){
		dbglog("skygfx: saveConfig GetModuleFileName FAILED");
		return;
	}
	size_t nLen = strlen(modulePath);
	if(nLen >= 4){
		// .asi -> .ini, the same extension rewrite readIni does. Previously
		// saveConfig used the raw ASI path: load_file parsed the binary and
		// write_file's fopen("w") on the loaded/mapped ASI failed (sharing
		// violation) — so the Save INI button silently did nothing.
		modulePath[nLen-4] = '.';
		modulePath[nLen-3] = 'i';
		modulePath[nLen-2] = 'n';
		modulePath[nLen-1] = 'i';
	}
	saveConfigTo(modulePath);
}

bool
loadConfigFile(const char *path)
{
	if(!path){
		dbglog("skygfx: loadConfigFile(NULL) ignored");
		return false;
	}
	bool existed = readIniFile(path, config);
	refreshIni();	// mirror readInis()/reloadAllInis(): push values into postfx state + legacy menu
	if(dbglog_throttle("cfg_load"))
		dbglog("skygfx: loadConfig %s (%s)", path, existed ? "ok" : "FAIL missing/unreadable");
	return existed;
}

// load asi ini again after having read stream ini as we need to know radiosity settings
void
afterStreamIni(void)
{
	readInis();
	// Shadow facade: readInis() has now populated Config from skygfx.ini (the
	// [Shadows] surface), so this is the earliest point the mode can be
	// resolved. Shadows_Init() is idempotent; Shadows_ConfigureFromIni maps
	// shadowMode (clamped 0..3) plus the modelled levers onto the facade.
	// Without this the mode stayed at the LEGACY default and the contract
	// gate never saw shadowMode=2.
	Shadows_Init();
	Shadows_ConfigureFromIni(config);
	dbglog("[Shadows] mode=%d (%s) from ini=%d contract=%d",
	       (int)Shadows_Mode(), Shadows_ModeName(Shadows_Mode()),
	       config ? config->shadowMode : -1, Shadows_ContractActive());
	// Fallback WndProc-guard install (normally already done by DllMain's
	// UI_InstallWndProcGuardEarly). Runs at state 8, i.e. AFTER the logo/intro
	// movie states - it cannot protect them, it only covers a runtime-injected
	// load. No-op if d3d9device is not up yet.
	UI_InstallWndProcGuard(d3d9device);
}
// Debug-menu accessors (debugmenu_ui.cpp): [General] NoiseQuality lives in
// the TU-static g_noiseQuality above, so the in-game menu reaches it through
// these instead of a cross-TU extern. set runs refreshIni's regen path via
// GenerateUtilityTexture (RW must be up — only called while drawing).
int  menuGetNoiseQuality(void) { return g_noiseQuality; }
void menuSetNoiseQuality(int q) { g_noiseQuality = q; }
