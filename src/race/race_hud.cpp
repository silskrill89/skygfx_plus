// R09 race HUD layer (timer / lap / position / checkpoint / speed / banner).
// See race_hud.h and docs/reports/race-R09-hud.md.
//
// Hardening notes:
//  - fixed static POD state (.bss) + bounded static Im2D vertex/index arrays;
//    no heap, no C++ objects with destructors in SEH-fenced functions
//    (/Zc:threadSafeInit- safe), no new textures/shaders/COM refs
//  - disabled path (config NULL / raceEnable=0 / legacyFaithful=1 /
//    raceHudEnable=0) returns before any checkpoint/RaceState query or draw
//    work and emits at most one one-shot skip receipt per reason
//  - speed is derived from the R06 tracked position + totalMs delta (no
//    game-memory reads); non-finite/absurd deltas reset the anchor
//  - layout is authored on the SA 640x448 canvas and scaled at render time
//    to the live screen size; panels sit top-left / top-right, clear of the
//    bottom-left SA radar; menu/pause gate via verified 0xBA67A4 byte
//  - rects draw through the in-tree 3-layer state guard + guardedIm2DRender;
//    text draws through the verified vanilla CFont entry points (cdecl) with
//    the CFont style block snapshotted/restored in __finally; restore runs
//    on success and fault alike; no game-address hook is installed here
//  - RenderScene is called by R10 from the HUD pass; fails closed

#include "race_hud.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

// Existing in-tree wrapper/globals (declared in main_scene.cpp / postfx_internal.h).
extern void _rwD3D9RenderStateFlushCache(void);
extern void *overrideIm2dPixelShader;

static RaceHudState g_rh;

// Bounded static Im2D geometry buffers (no heap; single render thread).
static RwIm2DVertex    g_hudVerts[RACE_HUD_MAX_VERTS];
static RwImVertexIndex g_hudIdx[RACE_HUD_MAX_INDICES];
static int g_hudVCount = 0;
static int g_hudICount = 0;
static float g_hudNearZ = 0.0f;

// ---- verified vanilla CFont entry points (cdecl; prologues verified in
// gta_sa.exe, same ABI as menu_native.cpp) --------------------------------
struct HudRGBA { unsigned char r, g, b, a; };

typedef void (__cdecl *HudCFont_SetScale_t)(float w, float h);
typedef void (__cdecl *HudCFont_SetColor_t)(HudRGBA color);
typedef void (__cdecl *HudCFont_SetFontStyle_t)(unsigned char style);
typedef void (__cdecl *HudCFont_SetDropColor_t)(HudRGBA color);
typedef void (__cdecl *HudCFont_SetEdge_t)(signed char edge);
typedef void (__cdecl *HudCFont_SetOrientation_t)(unsigned char align);
typedef void (__cdecl *HudCFont_SetWrapx_t)(float value);
typedef void (__cdecl *HudCFont_SetCentreSize_t)(float value);
typedef void (__cdecl *HudCFont_SetRightJustifyWrap_t)(float value);
typedef void (__cdecl *HudCFont_SetProportional_t)(int on);
typedef void (__cdecl *HudCFont_SetBackground_t)(int enable, int includeWrap);
typedef void (__cdecl *HudCFont_PrintString_t)(float x, float y, const char* text);
typedef void (__cdecl *HudCFont_RenderFontBuffer_t)(void);

static HudCFont_SetScale_t          H_fontSetScale       = (HudCFont_SetScale_t)0x719380;
static HudCFont_SetColor_t          H_fontSetColor       = (HudCFont_SetColor_t)0x719430;
static HudCFont_SetFontStyle_t      H_fontSetStyle       = (HudCFont_SetFontStyle_t)0x719490;
static HudCFont_SetWrapx_t          H_fontSetWrapx       = (HudCFont_SetWrapx_t)0x7194D0;
static HudCFont_SetCentreSize_t     H_fontSetCentreSize  = (HudCFont_SetCentreSize_t)0x7194E0;
static HudCFont_SetRightJustifyWrap_t H_fontSetRightWrap = (HudCFont_SetRightJustifyWrap_t)0x7194F0;
static HudCFont_SetDropColor_t      H_fontSetDropColor   = (HudCFont_SetDropColor_t)0x719510;
static HudCFont_SetEdge_t           H_fontSetEdge        = (HudCFont_SetEdge_t)0x719590;
static HudCFont_SetProportional_t   H_fontSetProportional = (HudCFont_SetProportional_t)0x7195B0;
static HudCFont_SetBackground_t     H_fontSetBackground  = (HudCFont_SetBackground_t)0x7195C0;
static HudCFont_SetOrientation_t    H_fontSetOrientation = (HudCFont_SetOrientation_t)0x719610;
static HudCFont_PrintString_t       H_fontPrintString    = (HudCFont_PrintString_t)0x71A700;
static HudCFont_RenderFontBuffer_t  H_fontRenderBuffer   = (HudCFont_RenderFontBuffer_t)0x719840;

// ---- palette (SA HUD / menu conventions, neutral) -------------------------
#define HUD_ALIGN_CENTER  0
#define HUD_ALIGN_LEFT    1
#define HUD_ALIGN_RIGHT   2

#define HUD_FONT_MENU     2

static void H_Log(const char* fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static int H_FiniteF(float v)
{
	return (v == v) && (v > -1e30f) && (v < 1e30f);
}

static int H_Finite3(float x, float y, float z)
{
	return H_FiniteF(x) && H_FiniteF(y) && H_FiniteF(z);
}

static void H_CopyStr(char* dst, size_t cap, const char* src)
{
	size_t i = 0;
	if(dst == NULL || cap == 0) return;
	if(src != NULL){
		while(i + 1 < cap && src[i] != '\0'){
			dst[i] = src[i];
			i++;
		}
	}
	dst[i] = '\0';
}

static unsigned int H_NextGen(unsigned int prev)
{
	unsigned int g = prev + 1u;
	if(g == 0u) g = 1u;
	return g;
}

static unsigned int H_HashStr(const char* s)
{
	unsigned int h = 2166136261u;
	if(s == NULL) return 0u;
	while(*s != '\0'){
		h ^= (unsigned char)*s++;
		h *= 16777619u;
	}
	return h;
}

const char* RaceHud_SkipReasonName(int reason)
{
	switch(reason){
	case RACE_HUD_SKIP_NONE:         return "none";
	case RACE_HUD_SKIP_NO_CONFIG:    return "no_config";
	case RACE_HUD_SKIP_DISABLED:     return "disabled";
	case RACE_HUD_SKIP_HUD_DISABLED: return "hud_disabled";
	case RACE_HUD_SKIP_INACTIVE:     return "inactive";
	case RACE_HUD_SKIP_ABORTED:      return "aborted";
	case RACE_HUD_SKIP_PAUSED:       return "paused";
	case RACE_HUD_SKIP_NO_SCREEN:    return "no_screen";
	case RACE_HUD_SKIP_NO_VIEW:      return "no_view";
	case RACE_HUD_SKIP_BAD_VIEW:     return "bad_view";
	case RACE_HUD_SKIP_NO_DEVICE:    return "no_device";
	default:                         return "unknown";
	}
}

// One-shot skip receipt per reason (bounded: <= RACE_HUD_SKIP_COUNT lines).
static void H_EmitSkip(int reason)
{
	unsigned int bit;
	if(reason <= RACE_HUD_SKIP_NONE || reason >= RACE_HUD_SKIP_COUNT) return;
	g_rh.lastSkipReason = reason;
	bit = 1u << (unsigned)reason;
	if(g_rh.skipMask & bit) return;
	g_rh.skipMask |= bit;
	H_Log("[Race] hud skip reason=%s", RaceHud_SkipReasonName(reason));
}

static void H_EmitFault(const char* tag, const char* where)
{
	if(dbglog_first(tag))
		H_Log("[Race] hud fault where=%s", where);
}

static void H_ClearPrepared(void)
{
	RaceHudState* st = &g_rh;
	if(st->prepared == 0 && st->lineCount == 0 && st->rectCount == 0 &&
	   st->phase == 0 && st->finished == 0 && st->countdown == 0)
		return;
	st->prepared = 0;
	st->phase = 0;
	st->finished = 0;
	st->countdown = 0;
	st->lap = 0;
	st->lapCount = 0;
	st->cpIndex = 0;
	st->cpCount = 0;
	st->place = 0;
	st->placeTotal = 0;
	st->units = 0;
	st->timerMs = 0;
	st->speedDisplay = 0;
	st->speedValid = 0;
	st->routeId[0] = '\0';
	st->timeSec = 0.0f;
	st->lineCount = 0;
	st->rectCount = 0;
	memset(st->lines, 0, sizeof(st->lines));
	memset(st->rects, 0, sizeof(st->rects));
	st->readySigValid = 0;
	st->lastRenderElements = -1;
}

static int H_ConfigGate(int* outSkip)
{
	Config* cfg = config;
	if(cfg == NULL){ if(outSkip) *outSkip = RACE_HUD_SKIP_NO_CONFIG; return 0; }
	if(cfg->raceEnable == 0 || cfg->legacyFaithful != 0){
		if(outSkip) *outSkip = RACE_HUD_SKIP_DISABLED;
		return 0;
	}
	if(cfg->raceHudEnable == 0){
		if(outSkip) *outSkip = RACE_HUD_SKIP_HUD_DISABLED;
		return 0;
	}
	if(outSkip) *outSkip = RACE_HUD_SKIP_NONE;
	return 1;
}

// CMenuManager::m_bMenuActive (+0x5C, 0xBA67A4) verified in
// docs/reports/native-settings-menu-plan.md §1.1/§4.2. Fail-closed on fault.
static int H_IsMenuActive(void)
{
	int active = 1;
	__try {
		active = (*(const volatile unsigned char*)(DWORD_PTR)RACE_HUD_MENU_ACTIVE_ADDR) ? 1 : 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		active = 1;
	}
	return active;
}

static int H_RaceLiveNow(void)
{
	const RaceSessionState* sess;
	int phase;
	if(RaceCheckpoints_IsAborted()) return 0;
	if(RaceCheckpoints_IsActive() || RaceCheckpoints_IsFinished()) return 1;
	sess = RaceState_GetState();
	phase = sess ? sess->phase : RACE_PHASE_IDLE;
	if(phase == RACE_PHASE_COUNTDOWN || phase == RACE_PHASE_RUNNING ||
	   phase == RACE_PHASE_FINISHED)
		return 1;
	return 0;
}

// ===========================================================================
// Layout helpers (base 640x448 canvas)
// ===========================================================================

static void H_AddLine(RaceHudState* st, int align, float x, float y,
                      float sx, float sy,
                      unsigned char r, unsigned char g, unsigned char b, unsigned char a,
                      const char* text)
{
	RaceHudLine* ln;
	if(st->lineCount < 0 || st->lineCount >= RACE_HUD_MAX_LINES) return;
	ln = &st->lines[st->lineCount];
	memset(ln, 0, sizeof(*ln));
	ln->used = 1;
	ln->align = align;
	ln->x = x;
	ln->y = y;
	ln->scaleX = sx;
	ln->scaleY = sy;
	ln->r = r; ln->g = g; ln->b = b; ln->a = a;
	H_CopyStr(ln->text, sizeof(ln->text), text);
	st->lineCount++;
}

static void H_AddRect(RaceHudState* st, float x0, float y0, float x1, float y1,
                      unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
	RaceHudRect* rc;
	if(st->rectCount < 0 || st->rectCount >= RACE_HUD_MAX_RECTS) return;
	rc = &st->rects[st->rectCount];
	rc->x0 = x0; rc->y0 = y0; rc->x1 = x1; rc->y1 = y1;
	rc->r = r; rc->g = g; rc->b = b; rc->a = a;
	st->rectCount++;
}

static void H_FormatTime(char* out, size_t cap, unsigned int ms)
{
	unsigned int m, s, rest;
	if(out == NULL || cap == 0) return;
	if(ms > RACE_CP_TOTAL_CAP_MS) ms = RACE_CP_TOTAL_CAP_MS;
	m = ms / 60000u;
	rest = ms % 60000u;
	s = rest / 1000u;
	rest = rest % 1000u;
	_snprintf(out, cap, "%02u:%02u.%03u", m, s, rest);
	out[cap - 1] = '\0';
}

static void H_FormatPlace(char* out, size_t cap, int place)
{
	const char* suf = "th";
	int p100, p10;
	if(out == NULL || cap == 0) return;
	if(place < 1) place = 1;
	if(place > 99) place = 99;
	p100 = place % 100;
	p10 = place % 10;
	if(p100 < 11 || p100 > 13){
		if(p10 == 1) suf = "st";
		else if(p10 == 2) suf = "nd";
		else if(p10 == 3) suf = "rd";
	}
	_snprintf(out, cap, "%d%s", place, suf);
	out[cap - 1] = '\0';
}

// ===========================================================================
// Speed tracking (R06 tracked position + totalMs delta; no game-memory read)
// ===========================================================================

static void H_UpdateSpeed(RaceHudState* st, const RaceCheckpointState* cps)
{
	if(st == NULL) return;
	if(cps == NULL || !cps->hasPrev ||
	   !H_Finite3(cps->prevX, cps->prevY, cps->prevZ)){
		st->trackValid = 0;
		st->speedMps = 0.0f;
		st->speedValid = 0;
		return;
	}
	if(st->lastCpGen != cps->generation){
		st->lastCpGen = cps->generation;
		st->trackValid = 0;
	}
	if(!st->trackValid){
		st->trackValid = 1;
		st->lastPosMs = cps->totalMs;
		st->lastPosX = cps->prevX;
		st->lastPosY = cps->prevY;
		st->lastPosZ = cps->prevZ;
		return;
	}
	if(cps->totalMs == st->lastPosMs) return; // same tick: keep the anchor
	{
		unsigned int dt = (cps->totalMs > st->lastPosMs) ? (cps->totalMs - st->lastPosMs) : 0u;
		float dx = cps->prevX - st->lastPosX;
		float dy = cps->prevY - st->lastPosY;
		float dz = cps->prevZ - st->lastPosZ;
		float d2 = dx * dx + dy * dy + dz * dz;
		if(dt >= 4u && dt <= 1000u && H_FiniteF(d2) && d2 >= 0.0f && d2 <= 90000.0f){
			float dist = sqrtf(d2);
			float inst = dist / ((float)dt * 0.001f);
			if(H_FiniteF(dist) && H_FiniteF(inst) &&
			   inst >= 0.0f && inst <= RACE_HUD_SPEED_MAX_MPS){
				if(st->speedValid){
					float sm = st->speedMps * 0.75f + inst * 0.25f;
					if(H_FiniteF(sm) && sm >= 0.0f) st->speedMps = sm;
				} else {
					st->speedMps = inst;
					st->speedValid = 1;
				}
			}
		}
		st->lastPosMs = cps->totalMs;
		st->lastPosX = cps->prevX;
		st->lastPosY = cps->prevY;
		st->lastPosZ = cps->prevZ;
	}
}

// ===========================================================================
// Prepare: snapshot HUD model from R06 / R04 APIs
// ===========================================================================

static void H_LogReadyChange(void)
{
	RaceHudState* st = &g_rh;
	int flags = (st->finished ? 1 : 0) | (st->countdown ? 2 : 0);
	unsigned int cpGen = st->lastCpGen;
	int routeHash = (int)H_HashStr(st->routeId);
	if(st->readySigValid &&
	   st->lastReadyCpCount == st->cpCount &&
	   st->lastReadyLapCount == st->lapCount &&
	   st->lastReadyUnits == st->units &&
	   st->lastReadyFlags == flags &&
	   st->lastReadyPlace == st->place &&
	   st->lastReadyRouteHash == routeHash &&
	   st->lastReadyCpGen == cpGen)
		return;
	if(st->readyReceipts >= RACE_HUD_READY_RECEIPTS_MAX) return;
	st->lastReadyCpCount = st->cpCount;
	st->lastReadyLapCount = st->lapCount;
	st->lastReadyUnits = st->units;
	st->lastReadyFlags = flags;
	st->lastReadyPlace = st->place;
	st->lastReadyRouteHash = routeHash;
	st->lastReadyCpGen = cpGen;
	st->readySigValid = 1;
	st->readyReceipts++;
	H_Log("[Race] hud ready cps=%d laps=%d units=%s place=%d/%d flags=%d route=%s",
	      st->cpCount, st->lapCount,
	      st->units ? "mph" : "km/h",
	      st->place, st->placeTotal, flags, st->routeId);
}

static int H_PrepareInner(float timeSeconds)
{
	RaceHudState* st = &g_rh;
	Config* cfg = config;
	const RaceSessionState* sess;
	const RaceCheckpointState* cps = NULL;
	int cpLive, cpFinished, cpAborted, phase, finished, countdown, live;
	int cpCount = 0, cpIndex = 0, lap = 0, lapCount = 1;
	unsigned int timerMs = 0u;
	int place = 1, units, speedDisp = 0;
	const char* routeId = "";
	char timeStr[24];
	char placeStr[16];
	char line[64];
	float t;
	int i;

	if(H_IsMenuActive()){
		H_EmitSkip(RACE_HUD_SKIP_PAUSED);
		H_ClearPrepared();
		return 0;
	}

	cpLive = RaceCheckpoints_IsActive() ? 1 : 0;
	cpFinished = RaceCheckpoints_IsFinished() ? 1 : 0;
	cpAborted = RaceCheckpoints_IsAborted() ? 1 : 0;
	sess = RaceState_GetState();
	phase = sess ? sess->phase : RACE_PHASE_IDLE;

	if(cpAborted || phase == RACE_PHASE_ABORTED){
		H_EmitSkip(RACE_HUD_SKIP_ABORTED);
		H_ClearPrepared();
		return 0;
	}
	live = (cpLive || cpFinished ||
	        phase == RACE_PHASE_COUNTDOWN || phase == RACE_PHASE_RUNNING ||
	        phase == RACE_PHASE_FINISHED) ? 1 : 0;
	if(!live){
		H_EmitSkip(RACE_HUD_SKIP_INACTIVE);
		H_ClearPrepared();
		return 0;
	}

	finished = (cpFinished || phase == RACE_PHASE_FINISHED) ? 1 : 0;
	countdown = (!finished && phase == RACE_PHASE_COUNTDOWN) ? 1 : 0;
	units = (cfg != NULL && cfg->raceUnits == 1) ? 1 : 0;

	if(cpLive || cpFinished){
		cps = RaceCheckpoints_GetState();
		cpCount = RaceCheckpoints_GetCount();
		if(cpCount < 0) cpCount = 0;
		if(cpCount > RACE_CP_MAX_POINTS) cpCount = RACE_CP_MAX_POINTS;
		lap = RaceCheckpoints_GetLap();
		lapCount = RaceCheckpoints_GetLapCount();
		timerMs = RaceCheckpoints_GetTotalMs();
		routeId = RaceCheckpoints_GetRouteId();
		if(routeId == NULL) routeId = "";
		if(cpCount > 0){
			int idx = RaceCheckpoints_GetIndex();
			cpIndex = finished ? cpCount : (idx + 1);
			if(cpIndex < 1) cpIndex = 1;
			if(cpIndex > cpCount) cpIndex = cpCount;
		}
	} else {
		timerMs = sess ? sess->elapsedMs : 0u;
		lap = sess ? sess->lap : 0;
		lapCount = sess ? sess->lapCount : 1;
		routeId = (sess != NULL && sess->raceId[0] != '\0') ? sess->raceId : "";
	}
	if(timerMs > RACE_CP_TOTAL_CAP_MS) timerMs = RACE_CP_TOTAL_CAP_MS;
	if(lapCount < 1) lapCount = 1;
	if(lapCount > RACE_CP_MAX_LAPS) lapCount = RACE_CP_MAX_LAPS;
	if(lap < 0) lap = 0;
	if(lap >= lapCount) lap = lapCount - 1;

	if(sess != NULL && sess->place >= 1) place = sess->place;
	if(place < 1) place = 1;
	if(place > RACE_HUD_PLACE_TOTAL) place = RACE_HUD_PLACE_TOTAL;

	H_UpdateSpeed(st, (cpLive || cpFinished) ? cps : NULL);
	if(finished){
		st->speedMps = 0.0f;
		st->speedValid = 0;
	}

	t = timeSeconds;
	if(!H_FiniteF(t) || t < 0.0f) t = 0.0f;
	if(t > 1e9f) t = 0.0f;
	t = fmodf(t, RACE_HUD_TIME_WRAP_S);
	if(!H_FiniteF(t) || t < 0.0f) t = 0.0f;

	// ---- lines / rects (base 640x448 canvas) ----
	st->lineCount = 0;
	st->rectCount = 0;
	memset(st->lines, 0, sizeof(st->lines));
	memset(st->rects, 0, sizeof(st->rects));

	H_FormatTime(timeStr, sizeof(timeStr), timerMs);
	H_FormatPlace(placeStr, sizeof(placeStr), place);
	if(st->speedValid){
		float v = st->speedMps * (units ? RACE_HUD_MPH_PER_MPS : RACE_HUD_KMH_PER_MPS);
		if(H_FiniteF(v) && v > 0.0f){
			speedDisp = (int)(v + 0.5f);
			if(speedDisp < 0) speedDisp = 0;
			if(speedDisp > RACE_HUD_SPEED_MAX_DISPLAY) speedDisp = RACE_HUD_SPEED_MAX_DISPLAY;
		}
	}

	// Top-left panel: timer / lap / position.
	H_AddRect(st, 18.0f, 14.0f, 210.0f, 96.0f, 0, 0, 0, 150);
	H_AddRect(st, 18.0f, 14.0f, 21.0f, 96.0f, 172, 203, 241, 210);
	_snprintf(line, sizeof(line), "TIME %s", timeStr);
	line[sizeof(line) - 1] = '\0';
	H_AddLine(st, HUD_ALIGN_LEFT, 26.0f, 18.0f, 0.60f, 1.15f,
	          255, 255, 255, 255, line);
	if(lapCount > 1){
		_snprintf(line, sizeof(line), "LAP %d/%d", lap + 1, lapCount);
		line[sizeof(line) - 1] = '\0';
		H_AddLine(st, HUD_ALIGN_LEFT, 26.0f, 50.0f, 0.46f, 0.90f,
		          172, 203, 241, 255, line);
	}
	_snprintf(line, sizeof(line), "POS %s/%d", placeStr, RACE_HUD_PLACE_TOTAL);
	line[sizeof(line) - 1] = '\0';
	H_AddLine(st, HUD_ALIGN_LEFT, 26.0f, 70.0f, 0.46f, 0.90f,
	          172, 203, 241, 255, line);

	// Top-right panel: checkpoint / speed.
	H_AddRect(st, 468.0f, 14.0f, 622.0f, 72.0f, 0, 0, 0, 150);
	H_AddRect(st, 619.0f, 14.0f, 622.0f, 72.0f, 172, 203, 241, 210);
	if(cpCount > 0){
		_snprintf(line, sizeof(line), "CP %d/%d", cpIndex, cpCount);
		line[sizeof(line) - 1] = '\0';
		H_AddLine(st, HUD_ALIGN_RIGHT, 612.0f, 18.0f, 0.50f, 0.95f,
		          172, 203, 241, 255, line);
	}
	_snprintf(line, sizeof(line), "%d %s", speedDisp, units ? "mph" : "km/h");
	line[sizeof(line) - 1] = '\0';
	H_AddLine(st, HUD_ALIGN_RIGHT, 612.0f, 42.0f, 0.50f, 0.95f,
	          255, 255, 255, 255, line);

	// Center-top banner: countdown / finished.
	if(finished || countdown){
		unsigned char ba = 255;
		if(countdown){
			float pulse = 0.5f + 0.5f * sinf(t * 4.0f);
			if(!H_FiniteF(pulse)) pulse = 0.5f;
			if(pulse < 0.0f) pulse = 0.0f;
			if(pulse > 1.0f) pulse = 1.0f;
			ba = (unsigned char)(170.0f + 85.0f * pulse);
		}
		H_AddRect(st, 210.0f, 112.0f, 430.0f, 148.0f, 0, 0, 0, 150);
		H_AddRect(st, 210.0f, 112.0f, 213.0f, 148.0f, 255, 196, 64, 220);
		H_AddLine(st, HUD_ALIGN_CENTER, 320.0f, 119.0f, 0.72f, 1.30f,
		          255, 196, 64, ba, finished ? "FINISHED" : "COUNTDOWN");
	}

	st->generation = H_NextGen(st->generation);
	st->prepared = 1;
	st->phase = phase;
	st->finished = finished;
	st->countdown = countdown;
	st->lap = lap;
	st->lapCount = lapCount;
	st->cpIndex = cpIndex;
	st->cpCount = cpCount;
	st->place = place;
	st->placeTotal = RACE_HUD_PLACE_TOTAL;
	st->units = units;
	st->timerMs = timerMs;
	st->speedDisplay = speedDisp;
	st->speedMps = st->speedValid ? st->speedMps : 0.0f;
	H_CopyStr(st->routeId, sizeof(st->routeId), routeId);
	st->timeSec = t;

	// Keep the receipt signature compatible (uses track generation / route).
	(void)i;
	H_LogReadyChange();
	return st->lineCount;
}

int RaceHud_Prepare(float timeSeconds)
{
	int skip = RACE_HUD_SKIP_NONE;
	int rc = 0;
	if(!H_ConfigGate(&skip)){
		H_EmitSkip(skip);
		H_ClearPrepared();
		return 0;
	}
	__try {
		rc = H_PrepareInner(timeSeconds);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_rh.faultCount++;
		if(g_rh.faultCount < 0) g_rh.faultCount = 0;
		g_rh.prepared = 0;
		g_rh.lineCount = 0;
		g_rh.rectCount = 0;
		H_EmitFault("RaceHudFaultPrepare", "prepare");
		rc = 0;
	}
	return rc;
}

// ===========================================================================
// Screen snapshot (RsGlobal; Scene.camera framebuffer fallback)
// ===========================================================================

static int H_FillScreenInner(RaceHudView* out)
{
	float sw = 0.0f, sh = 0.0f;
	if(RsGlobal != NULL){
		sw = (float)RsGlobal->MaximumWidth;
		sh = (float)RsGlobal->MaximumHeight;
	}
	if(!H_FiniteF(sw) || !H_FiniteF(sh) || !(sw >= 1.0f) || !(sh >= 1.0f)){
		RwCamera* cam = Scene.camera;
		if(cam != NULL && cam->frameBuffer != NULL){
			sw = (float)cam->frameBuffer->width;
			sh = (float)cam->frameBuffer->height;
		}
	}
	if(!H_FiniteF(sw) || !H_FiniteF(sh) || !(sw >= 1.0f) || !(sh >= 1.0f)) return 0;
	if(sw > 16384.0f) sw = 16384.0f;
	if(sh > 16384.0f) sh = 16384.0f;
	out->screenW = sw;
	out->screenH = sh;
	return 1;
}

int RaceHud_FillScreen(RaceHudView* out)
{
	int ok = 0;
	if(out == NULL) return 0;
	__try {
		ok = H_FillScreenInner(out);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
		H_EmitFault("RaceHudFaultScreen", "screen");
	}
	if(!ok) memset(out, 0, sizeof(*out));
	return ok;
}

static int H_ViewValid(const RaceHudView* v)
{
	if(v == NULL) return 0;
	if(!H_FiniteF(v->screenW) || !(v->screenW >= 1.0f) || v->screenW > 16384.0f) return 0;
	if(!H_FiniteF(v->screenH) || !(v->screenH >= 1.0f) || v->screenH > 16384.0f) return 0;
	return 1;
}

// ===========================================================================
// Rects: own Im2D triangle list (base canvas -> screen pixels)
// ===========================================================================

static float H_ClampCoord(float v)
{
	if(!H_FiniteF(v)) return 0.0f;
	if(v < -8192.0f) return -8192.0f;
	if(v > 8192.0f) return 8192.0f;
	return v;
}

static int H_AddQuad(float x0, float y0, float x1, float y1,
                     float x2, float y2, float x3, float y3,
                     unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
	int base, i;
	RwIm2DVertex* v;
	float xs[4], ys[4];

	if(!H_Finite3(x0, y0, 1.0f) || !H_Finite3(x1, y1, 1.0f) ||
	   !H_Finite3(x2, y2, 1.0f) || !H_Finite3(x3, y3, 1.0f))
		return 0;
	if(g_hudVCount + 4 > RACE_HUD_MAX_VERTS) return 0;
	if(g_hudICount + 6 > RACE_HUD_MAX_INDICES) return 0;
	if(g_hudVCount + 4 > 65535) return 0;

	xs[0] = H_ClampCoord(x0); ys[0] = H_ClampCoord(y0);
	xs[1] = H_ClampCoord(x1); ys[1] = H_ClampCoord(y1);
	xs[2] = H_ClampCoord(x2); ys[2] = H_ClampCoord(y2);
	xs[3] = H_ClampCoord(x3); ys[3] = H_ClampCoord(y3);

	base = g_hudVCount;
	for(i = 0; i < 4; i++){
		v = &g_hudVerts[base + i];
		RwIm2DVertexSetScreenX(v, xs[i]);
		RwIm2DVertexSetScreenY(v, ys[i]);
		RwIm2DVertexSetScreenZ(v, g_hudNearZ);
		RwIm2DVertexSetRecipCameraZ(v, 1.0f);
		RwIm2DVertexSetU(v, 0.0f, 1.0f);
		RwIm2DVertexSetV(v, 0.0f, 1.0f);
		RwIm2DVertexSetIntRGBA(v, (RwUInt32)r, (RwUInt32)g, (RwUInt32)b, (RwUInt32)a);
	}
	g_hudIdx[g_hudICount + 0] = (RwImVertexIndex)(base + 0);
	g_hudIdx[g_hudICount + 1] = (RwImVertexIndex)(base + 1);
	g_hudIdx[g_hudICount + 2] = (RwImVertexIndex)(base + 2);
	g_hudIdx[g_hudICount + 3] = (RwImVertexIndex)(base + 0);
	g_hudIdx[g_hudICount + 4] = (RwImVertexIndex)(base + 2);
	g_hudIdx[g_hudICount + 5] = (RwImVertexIndex)(base + 3);
	g_hudVCount += 4;
	g_hudICount += 6;
	return 1;
}

static int H_BuildRects(const RaceHudView* view, int* outVerts, int* outIdx, int* outQuads)
{
	RaceHudState* st = &g_rh;
	float sx = view->screenW / RACE_HUD_BASE_W;
	float sy = view->screenH / RACE_HUD_BASE_H;
	int i, quads = 0;

	g_hudVCount = 0;
	g_hudICount = 0;
	g_hudNearZ = 0.0f;
	__try {
		g_hudNearZ = RwIm2DGetNearScreenZ();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_hudNearZ = 0.0f;
	}
	if(!H_FiniteF(g_hudNearZ)) g_hudNearZ = 0.0f;
	if(!H_FiniteF(sx) || !H_FiniteF(sy) || !(sx > 0.0f) || !(sy > 0.0f)) return 0;

	for(i = 0; i < st->rectCount && i < RACE_HUD_MAX_RECTS; i++){
		const RaceHudRect* rc = &st->rects[i];
		float x0 = rc->x0 * sx;
		float y0 = rc->y0 * sy;
		float x1 = rc->x1 * sx;
		float y1 = rc->y1 * sy;
		int before = g_hudVCount;
		if(!H_Finite3(x0, y0, 1.0f) || !H_Finite3(x1, y1, 1.0f)) continue;
		if(x1 <= x0 || y1 <= y0) continue;
		H_AddQuad(x0, y0, x1, y0, x1, y1, x0, y1,
		          rc->r, rc->g, rc->b, rc->a);
		if(g_hudVCount > before) quads++;
	}
	if(outVerts) *outVerts = g_hudVCount;
	if(outIdx) *outIdx = g_hudICount;
	if(outQuads) *outQuads = quads;
	return quads;
}

static int H_DrawRects(int nVerts, int nIdx)
{
	DWORD rawGeom[RAW_GEOM_STATE_COUNT];
	int rawSaved = 0;
	int imStored = 0;
	int cullSaved = 0;
	int drawn = 0;
	int faulted = 0;
	RwUInt32 cullMode = rwCULLMODECULLNONE;

	if(nVerts <= 0 || nIdx <= 0) return 0;
	if(nVerts > RACE_HUD_MAX_VERTS || nIdx > RACE_HUD_MAX_INDICES) return 0;
	if(d3d9device == NULL) return 0;
	memset(rawGeom, 0, sizeof(rawGeom));

	__try {
		__try {
			rawSaved = SaveRawGeomStates(rawGeom) ? 1 : 0;
			cullMode = pipeEnterCullMode();
			cullSaved = 1;
			pipeForceCullMode(rwCULLMODECULLNONE);

			CPostEffects::ImmediateModeRenderStatesStore();
			imStored = 1;
			CPostEffects::ImmediateModeRenderStatesSet();

			// Vertex-coloured, untextured, unlit alpha-blended 2D overlay.
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
			_rwD3D9RenderStateFlushCache();
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
				d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
				d3d9device->SetTexture(0, NULL);
			}

			// In-tree SEH choke-point: checks verts/idx, Scene.camera and the
			// begun-camera gate (0xC9BCC0), clears overrideIm2dPixelShader.
			drawn = guardedIm2DRender(NULL, rwPRIMTYPETRILIST,
			                          g_hudVerts, nVerts,
			                          g_hudIdx, nIdx, "race_hud") ? 1 : 0;
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			faulted = 1;
		}
	} __finally {
		if(imStored){
			CPostEffects::ImmediateModeRenderStatesReStore();
			imStored = 0;
		}
		if(cullSaved){
			pipeExitCullMode(cullMode);
			cullSaved = 0;
		}
		if(rawSaved){
			RestoreRawGeomStates(rawGeom);
			rawSaved = 0;
		}
	}

	if(faulted){
		H_EmitFault("RaceHudFaultRect", "rect");
		return 0;
	}
	return drawn;
}

// ===========================================================================
// Text: verified vanilla CFont entry points, state snapshot/restore + SEH
// ===========================================================================

static int H_CFontStateSave(unsigned char* out)
{
	if(out == NULL) return 0;
	__try {
		memcpy(out, (const void*)(DWORD_PTR)RACE_HUD_CFONT_STATE_ADDR, RACE_HUD_CFONT_STATE_SIZE);
		return 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

static void H_CFontStateRestore(const unsigned char* in)
{
	if(in == NULL) return;
	__try {
		memcpy((void*)(DWORD_PTR)RACE_HUD_CFONT_STATE_ADDR, in, RACE_HUD_CFONT_STATE_SIZE);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

static int H_DrawText(const RaceHudView* v)
{
	unsigned char snap[RACE_HUD_CFONT_STATE_SIZE];
	DWORD rawGeom[RAW_GEOM_STATE_COUNT];
	int snapOk = 0;
	int rawSaved = 0;
	int imStored = 0;
	int cullSaved = 0;
	int drawn = 0;
	int faulted = 0;
	RwUInt32 cullMode = rwCULLMODECULLNONE;
	RaceHudState* st = &g_rh;
	float sx, sy;
	int i;
	HudRGBA drop;

	if(st->lineCount <= 0) return 0;
	if(d3d9device == NULL) return 0;
	if(!H_FiniteF(v->screenW) || !H_FiniteF(v->screenH) || !(v->screenW > 0.0f) || !(v->screenH > 0.0f))
		return 0;
	sx = v->screenW / RACE_HUD_BASE_W;
	sy = v->screenH / RACE_HUD_BASE_H;
	if(!H_FiniteF(sx) || !H_FiniteF(sy) || !(sx > 0.0f) || !(sy > 0.0f)) return 0;

	memset(rawGeom, 0, sizeof(rawGeom));
	memset(snap, 0, sizeof(snap));
	drop.r = 0; drop.g = 0; drop.b = 0; drop.a = 255;

	__try {
		snapOk = H_CFontStateSave(snap);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		snapOk = 0;
	}

	__try {
		__try {
			rawSaved = SaveRawGeomStates(rawGeom) ? 1 : 0;
			cullMode = pipeEnterCullMode();
			cullSaved = 1;
			pipeForceCullMode(rwCULLMODECULLNONE);

			CPostEffects::ImmediateModeRenderStatesStore();
			imStored = 1;
			CPostEffects::ImmediateModeRenderStatesSet();

			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
			_rwD3D9RenderStateFlushCache();
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
				d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
				d3d9device->SetTexture(0, NULL);
			}

			// Vanilla CFont style block (same conventions as the menu layer).
			H_fontSetBackground(0, 0);
			H_fontSetProportional(1);
			H_fontSetStyle(HUD_FONT_MENU);
			H_fontSetWrapx(v->screenW - 10.0f);
			H_fontSetRightWrap(10.0f);
			H_fontSetCentreSize(v->screenW);
			H_fontSetEdge(2);
			H_fontSetDropColor(drop);

			for(i = 0; i < st->lineCount && i < RACE_HUD_MAX_LINES; i++){
				const RaceHudLine* ln = &st->lines[i];
				float px, py, scx, scy;
				HudRGBA col;
				if(!ln->used || ln->text[0] == '\0') continue;
				px = ln->x * sx;
				py = ln->y * sy;
				scx = ln->scaleX * sx;
				scy = ln->scaleY * sy;
				if(!H_Finite3(px, py, 1.0f) || !H_FiniteF(scx) || !H_FiniteF(scy)) continue;
				if(!(scx > 0.0f) || !(scy > 0.0f)) continue;
				col.r = ln->r; col.g = ln->g; col.b = ln->b; col.a = ln->a;
				H_fontSetScale(scx, scy);
				H_fontSetColor(col);
				H_fontSetOrientation((unsigned char)ln->align);
				H_fontPrintString(px, py, ln->text);
				drawn++;
			}
			if(drawn > 0)
				H_fontRenderBuffer();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			faulted = 1;
		}
	} __finally {
		if(snapOk){
			H_CFontStateRestore(snap);
			snapOk = 0;
		}
		if(imStored){
			CPostEffects::ImmediateModeRenderStatesReStore();
			imStored = 0;
		}
		if(cullSaved){
			pipeExitCullMode(cullMode);
			cullSaved = 0;
		}
		if(rawSaved){
			RestoreRawGeomStates(rawGeom);
			rawSaved = 0;
		}
	}

	if(faulted){
		H_EmitFault("RaceHudFaultText", "text");
		return 0;
	}
	return drawn;
}

static void H_LogRenderChange(int elements)
{
	RaceHudState* st = &g_rh;
	if(elements <= 0) return;
	if(st->renderReceipts > 0 && elements == st->lastRenderElements) return;
	if(st->renderReceipts >= RACE_HUD_RENDER_RECEIPTS_MAX) return;
	st->lastRenderElements = elements;
	st->renderReceipts++;
	H_Log("[Race] hud render elements=%d", elements);
}

// ===========================================================================
// Render entry
// ===========================================================================

int RaceHud_Render(const RaceHudView* view)
{
	RaceHudState* st = &g_rh;
	int skip = RACE_HUD_SKIP_NONE;
	int nVerts = 0, nIdx = 0, nQuads = 0;
	int rectDrawn = 0, textDrawn = 0, elements;

	if(!H_ConfigGate(&skip)){
		H_EmitSkip(skip);
		return 0;
	}
	if(st->prepared == 0 || st->lineCount <= 0) return 0;
	if(d3d9device == NULL){
		H_EmitSkip(RACE_HUD_SKIP_NO_DEVICE);
		return 0;
	}
	if(view == NULL){
		H_EmitSkip(RACE_HUD_SKIP_NO_VIEW);
		return 0;
	}
	if(!H_ViewValid(view)){
		H_EmitSkip(RACE_HUD_SKIP_BAD_VIEW);
		return 0;
	}
	if(H_IsMenuActive()){
		H_EmitSkip(RACE_HUD_SKIP_PAUSED);
		return 0;
	}
	if(!H_RaceLiveNow()){
		// Stale snapshot between Prepare and Render: drop it quietly.
		H_ClearPrepared();
		return 0;
	}
	if(!H_FiniteF(view->screenW) || !H_FiniteF(view->screenH) ||
	   !(view->screenW > 0.0f) || !(view->screenH > 0.0f)) return 0;

	__try {
		H_BuildRects(view, &nVerts, &nIdx, &nQuads);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		st->faultCount++;
		if(st->faultCount < 0) st->faultCount = 0;
		H_EmitFault("RaceHudFaultBuild", "build");
		return 0;
	}
	if(nQuads > 0 && nVerts > 0 && nIdx > 0){
		if(H_DrawRects(nVerts, nIdx)) rectDrawn = nQuads;
	}
	textDrawn = H_DrawText(view);

	elements = rectDrawn + textDrawn;
	if(elements <= 0) return 0;
	st->renderElements = elements;
	if(st->renderFrames < 1000000000) st->renderFrames++;
	H_LogRenderChange(elements);
	return elements;
}

int RaceHud_RenderScene(void)
{
	RaceHudView view;
	int skip = RACE_HUD_SKIP_NONE;
	if(!H_ConfigGate(&skip)){
		H_EmitSkip(skip);
		return 0;
	}
	memset(&view, 0, sizeof(view));
	if(!RaceHud_FillScreen(&view)){
		H_EmitSkip(RACE_HUD_SKIP_NO_SCREEN);
		return 0;
	}
	return RaceHud_Render(&view);
}

// ===========================================================================
// Queries
// ===========================================================================

const RaceHudState* RaceHud_GetState(void)
{
	return &g_rh;
}

int RaceHud_IsPrepared(void)
{
	return g_rh.prepared ? 1 : 0;
}

int RaceHud_GetVersion(void)
{
	return RACE_HUD_API_VERSION;
}

// R09 link anchor removed by R10: RaceHud_Prepare and RaceHud_RenderScene are
// now referenced from the verified per-frame / RenderEffects call sites in
// src/core/main_scene.cpp, so /OPT:REF retains this TU and its bounded
// receipt templates.
