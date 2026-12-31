// vehicle_specular.cpp - specular/BRDF constant surface: light
// uploads, material colour and PBR parameter helpers. Split from
// vehiclePipe.cpp (pure move); role contract in vehicle_specular.h.
#include "vehicle_specular.h"
#include "diagnostics.h"
#include <windows.h>
#include <math.h>
// vehicle_state.cpp (the header that would normally declare it is outside
// this change's write scope)
bool vehPaintSamplerGuard(int stage, const char *texName);
// Classify a packed material colour into a paint marker type.
// Used by the [CopTrim] misclassification guard.
extern int VehShaders_ClassifyPaintMarker(unsigned int rgb, int *outIdx);
// vehicle_glass.cpp / vehicle_glass.h - legacyFaithful master switch
bool vehLegacyFaithful(void);
// ---- moved body (verbatim from vehiclePipe.cpp) ----
void
uploadLightCol(RwUInt32 registerAddress, RpLight *l)
{
	if(!l){ RwD3D9SetVertexShaderConstant(registerAddress,(void*)black4f,1); return; }
	if(RpLightGetFlags(l) & rpLIGHTLIGHTATOMICS)
		RwD3D9SetVertexShaderConstant(registerAddress,(void*)&l->color,1);
	else
		RwD3D9SetVertexShaderConstant(registerAddress,(void*)black4f,1);
}

void uploadNoLights(void);

// ---- [VehParity] receipt --------------------------------------------------
// One line per lit vehicle draw, first 8 draws per session. Fields:
//   amb   - the ambient actually uploaded to VS c4 (after the shelter
//           dampening below)
//   src   - which input dominates amb: "pAmbient" when the uploaded value is
//           the game's own ambient light, "timecyc" when the shared timecycle
//           chain (which can only sit at or above it) won. Every stage of
//           GetTimecycleAmbient() ends in a channel-wise max against the game
//           ambient, so equality identifies the game value and the chain
//           never uploads less than vanilla - a src=timecyc draw is the
//           documented brightening, not a darkening.
//   sun   - the sun colour actually uploaded to VS c5 (zero when the
//           rpLIGHTLIGHTATOMICS gate is off, exactly what vanilla uploads)
//   atest - ALPHATESTENABLE as seen from this file at draw entry: left =
//           layer 2 (rw driver cache), right = layer 3 (device). The
//           callback-level hand-back (pipeExitAlphaMode canonicalises TRUE,
//           pipeline_state.cpp:1215) happens outside this file, so its true
//           in/out pair cannot be observed from here; this pair catches a
//           cache/device desync where the draw starts.
enum { VEH_PARITY_RECEIPT_MAX = 8 };
static int s_vehParityDraws = 0;

static float
vehParityAbs(float v)
{
	return v < 0.0f ? -v : v;
}

static const char *
vehParityAmbSource(const RwRGBAReal &amb)
{
	if(!pAmbient)
		return "timecyc";
	const RwRGBAReal &game = pAmbient->color;
	const float eps = 0.0005f;
	if(vehParityAbs(amb.red - game.red) <= eps &&
	   vehParityAbs(amb.green - game.green) <= eps &&
	   vehParityAbs(amb.blue - game.blue) <= eps)
		return "pAmbient";
	return "timecyc";
}

static void
vehParityReceipt(const RwRGBAReal &amb, const char *src, const float sun[3])
{
	if(s_vehParityDraws >= VEH_PARITY_RECEIPT_MAX)
		return;
	s_vehParityDraws++;
	RwUInt32 atestIn = 0;
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &atestIn);
	DWORD atestOut = 0;
	if(d3d9device)
		d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &atestOut);
	dbglog("[VehParity] amb=(%.3f,%.3f,%.3f) src=%s sun=(%.3f,%.3f,%.3f) atest=%lu/%lu",
		amb.red, amb.green, amb.blue, src, sun[0], sun[1], sun[2],
		(unsigned long)atestIn, (unsigned long)atestOut);
}

// ---- [VehSpecRange] bounded receipt + light/spec domain guard --------------
// One line per out-of-domain light/spec value that feeds a VS constant upload,
// at most 8 emissions per session. The light/spec domain is [0,1]: NaN
// propagates as black in SM3.0, a negative value subtracts light (dark bands)
// and a value > 1 over-brightens (sodium-yellow / washed-out cars). The
// ordered tests double as the NaN filter (NaN compares false against
// everything). vehSpecRangeSanitize() returns every valid input bit-identical,
// so the default path uploads exactly the same bytes; only an anomalous value
// is clamped.
enum { VEH_SPEC_RANGE_RECEIPT_MAX = 8 };
static int s_vehSpecRangeLogged = 0;

static float
vehSpecRangeSanitize(float v)
{
	if(!(v >= 0.0f))
		return 0.0f;	// NaN, negative, -inf
	if(v > 1.0f)
		return 1.0f;	// overbright, +inf
	return v;
}

static bool
vehSpecRangeBad(const float v[3])
{
	return !(v[0] >= 0.0f && v[0] <= 1.0f) ||
	       !(v[1] >= 0.0f && v[1] <= 1.0f) ||
	       !(v[2] >= 0.0f && v[2] <= 1.0f);
}

static void
vehSpecRangeReceipt(const char *site, const float raw[3], const float san[3])
{
	if(!vehSpecRangeBad(raw) || s_vehSpecRangeLogged >= VEH_SPEC_RANGE_RECEIPT_MAX)
		return;
	s_vehSpecRangeLogged++;
	dbglog("[VehSpecRange] site=%s raw=(%.3f,%.3f,%.3f) san=(%.3f,%.3f,%.3f)",
	       site, raw[0], raw[1], raw[2], san[0], san[1], san[2]);
}

// [CopTrim] bounded receipt - first 8 draws per process, identifies near-white
// body materials without paint markers that were repressing trim as car paint,
// causing pale-cyan/cream patches from cyan sky IBL reflection.
enum { COPTRIM_RECEIPT_MAX = 8 };
static int s_copTrimLogged = 0;
static unsigned int copTrimLogged[COPTRIM_RECEIPT_MAX];

static bool
copTrimAlreadyLogged(unsigned int key)
{
	for(int i = 0; i < s_copTrimLogged; i++)
		if(copTrimLogged[i] == key)
			return true;
	return false;
}

static void
copTrimReceipt(unsigned int key)
{
	if(s_copTrimLogged >= COPTRIM_RECEIPT_MAX)
		return;
	for(int i = 0; i < s_copTrimLogged; i++)
		if(copTrimLogged[i] == key)
			return;
	copTrimLogged[s_copTrimLogged++] = key;
	dbglog("[CopTrim] site=%s", key ? "near-white body no-paint-marker" : "other");
}

// Check if a material is a near-white body material without a paint marker.
// These are the trim materials (vehiclegeneric256 etc.) that the PBR body path
// treats as body paint, but they are literal white/black with no marker,
// so white matCol x cyan sky/env mirror = pale-cyan/cream patches.
// Fix: force envEff (c3.x) to 0 and treat as matte shading.
static bool
isNearWhiteBodyMaterialWithoutPaintMarker(const RpMaterial *m)
{
	if(!m) return false;
	// Must be opaque
	if(m->color.alpha != 255) return false;
	// Check min rgb >= 224 (near-white)
	unsigned char minc = (unsigned char)min(m->color.red, min(m->color.green, m->color.blue));
	if(minc < 224) return false;
	// Check it is NOT a paint marker body slot
	const unsigned int rgb = (unsigned int)m->color.red |
	                         ((unsigned int)m->color.green << 8) |
	                         ((unsigned int)m->color.blue << 16);
	int idx = -1;
	VehShaders_ClassifyPaintMarker(rgb, &idx);
	if(idx >= 0) return false;	// has paint marker -> carcols substitution, leave alone
	return true;
}

// Clamp a 3-channel uploaded value in place, receipting the change once.
// A valid value returns before any write, so the call is a pure no-op on the
// default path. Returns true when any channel was clamped.
static bool
vehSpecRangeFix3(const char *site, float &a, float &b, float &c)
{
	const float raw[3] = { a, b, c };
	if(!vehSpecRangeBad(raw))
		return false;
	const float san[3] = {
		vehSpecRangeSanitize(raw[0]),
		vehSpecRangeSanitize(raw[1]),
		vehSpecRangeSanitize(raw[2])
	};
	vehSpecRangeReceipt(site, raw, san);
	a = san[0];
	b = san[1];
	c = san[2];
	return true;
}

// A light colour was already uploaded by the shared pipeUploadLightColor()
// helper (which gates on rpLIGHTLIGHTATOMICS). When the light passed that gate
// and its colour is out of domain, re-upload the clamped copy to the same
// register; a valid colour is left as the helper wrote it.
static void
vehGuardUploadedLightColor(const char *site, RpLight *l, int loc)
{
	if(!l || !(RpLightGetFlags(l) & rpLIGHTLIGHTATOMICS))
		return;
	const float raw[3] = { l->color.red, l->color.green, l->color.blue };
	if(!vehSpecRangeBad(raw))
		return;
	float col[4];
	col[0] = vehSpecRangeSanitize(raw[0]);
	col[1] = vehSpecRangeSanitize(raw[1]);
	col[2] = vehSpecRangeSanitize(raw[2]);
	col[3] = 1.0f;
	vehSpecRangeReceipt(site, raw, col);
	RwD3D9SetVertexShaderConstant(loc, col, 1);
}

// ---- [VehSun] cutscene/flag-leak flicker guard ----------------------------
// The game toggles rpLIGHTLIGHTATOMICS on pDirect around entity/cutscene
// passes (DeActivateDirectional/ActivateDirectional pairs). RenderFadingIn
// Buildings used to leave it off (fixed in envmap.cpp), and cutscene passes
// can still drop it for a single frame around the taxi draw. The vehicle sun
// upload is gated on that flag, so a 1-frame drop zeroed the sun and made the
// taxi body ~2x darker on alternating frames while ambient/road stayed stable.
// Hold the last active sun for ONE off-frame (non-legacyFaithful only) so a
// spurious 1-frame toggle does not blank the sun; a sustained intentional off
// (flag stays off for >1 frame) still resolves to zero, preserving dark cases.
// legacyFaithful keeps the vanilla gated upload. Receipt is change-only /
// throttled (1s) so the next run can prove no toggling.
static int s_vehSunHoldFrames = 0;
static int s_vehSunLastFlag = -1;
static int s_vehSunLastUsed = -1; // 0=zero 1=live 2=hold
static unsigned long s_vehSunLastLogMs = 0;

static void
vehSunReceipt(int flag, int used, const float col[3])
{
	unsigned long now = GetTickCount();
	bool changed = (flag != s_vehSunLastFlag || used != s_vehSunLastUsed);
	bool throttle = (s_vehSunLastLogMs == 0 || (unsigned long)(now - s_vehSunLastLogMs) >= 1000);
	if(!changed && !throttle)
		return;
	s_vehSunLastFlag = flag;
	s_vehSunLastUsed = used;
	s_vehSunLastLogMs = now ? now : 1;
	const char *usedStr = (used == 3) ? "pin" : ((used == 2) ? "hold" : ((used == 1) ? "live" : "zero"));
	dbglog("[VehSun] flag=%d used=%s col=(%.3f,%.3f,%.3f)",
		flag, usedStr, col[0], col[1], col[2]);
}

// ---- cutscene sun pin (intro-flash lane 3) --------------------------------
// During a cutscene the game rewrites pDirect's colour PER ENTITY DRAW
// (SetLightColoursForPedsCarsAndObjects fMult 0.35..1.0 -> the intro log's
// [VehSun]/[VehAmbient] live swings 0.996<->0.370), so a per-draw live read
// strobes the uploaded sun between vehicle draws 245 ms apart. Lane 2's
// canonical hooks (main_lights.cpp) re-assert ONE state at every entity
// choke point; this pin is the local fallback for their fail-closed install
// path and a dwell filter on any residual churn: the served sun colour only
// follows the live colour after it persists kVehSunPinDwellMs, so
// alternating values never leave this function. Outside a cutscene (and
// under legacyFaithful) the latch invalidates and the upload is byte-
// identical to before - VehSun gameplay semantics (live / 1-frame hold /
// vanilla gated zero) untouched.
// Gate: main_lights.cpp's CutsceneLight_GateActive - THE project gate (raw
// ms_running + sticky hold across the subscene gap, folds false under lf).
extern bool CutsceneLight_GateActive(void);
static const unsigned long kVehSunPinDwellMs = 500;
static RwRGBAReal s_vehSunPin     = { 0.0f, 0.0f, 0.0f, 1.0f };
static RwRGBAReal s_vehSunPinCand = { 0.0f, 0.0f, 0.0f, 1.0f };
static bool s_vehSunPinValid = false;
static bool s_vehSunPinCandValid = false;
static unsigned long s_vehSunPinSinceMs = 0;
static unsigned s_vehSunPinAdopts = 0;	// [VehAmbientSum] proof counter

// Feed the live sun colour into the pin latch; returns true while the pin
// is the active mode (the caller re-uploads s_vehSunPin over REG_directCol).
// Candidates are sanitized before storage (a NaN first draw must not poison
// the pinned upload; ordered compares would otherwise never converge).
static bool
vehSunPinUpdate(const RwRGBAReal &liveRaw)
{
	// Engage the sun pin for gameplay too (not just cutscene): the exterior
	// per-entity pDirect colour alternation must not reach the upload.
	// legacyFaithful stays byte-identical (no pin, no dwell).
	if(vehLegacyFaithful()){
		s_vehSunPinValid = false;
		s_vehSunPinCandValid = false;
		return false;
	}
	RwRGBAReal live = liveRaw;
	vehSpecRangeFix3("sunpin", live.red, live.green, live.blue);
	if(!s_vehSunPinValid){
		s_vehSunPin = live;
		s_vehSunPinValid = true;
		s_vehSunPinCandValid = false;
		++s_vehSunPinAdopts;
		return true;
	}
	if(live.red == s_vehSunPin.red && live.green == s_vehSunPin.green &&
	   live.blue == s_vehSunPin.blue){
		s_vehSunPinCandValid = false;	// converged: drop any pending candidate
		return true;
	}
	const unsigned long now = GetTickCount();
	if(!s_vehSunPinCandValid || live.red != s_vehSunPinCand.red ||
	   live.green != s_vehSunPinCand.green || live.blue != s_vehSunPinCand.blue){
		// New candidate: start its dwell, keep serving the pinned value.
		s_vehSunPinCand = live;
		s_vehSunPinSinceMs = now;
		s_vehSunPinCandValid = true;
		return true;
	}
	if((unsigned long)(now - s_vehSunPinSinceMs) >= kVehSunPinDwellMs){
		s_vehSunPin = s_vehSunPinCand;	// sustained: adopt
		s_vehSunPinCandValid = false;
		++s_vehSunPinAdopts;
	}
	return true;
}

// ---- [GarageSun] garage-volume sunlight gate ------------------------------
// Rule (zone-lighting fix): a vehicle inside a garage volume must receive NO
// direct sunlight unless the garage door opening is verified sunlit.
//   * Garage volume: outdoor sheltered space - currArea == 0 AND
//     CCullZones::PlayerNoRain() - the same predicate the exposure path uses
//     for garageDampen (postfx_colourfilter_modern.cpp). Garages are NOT
//     interiors (currArea stays 0), so this is the only volume signal
//     available without hooking engine garage state.
//   * Door-sun verification: this codebase exposes no garage-door open state
//     or door-opening transform, so the opening can never be PROVEN sunlit.
//     The conservative assumption is therefore "not verified sunlit" ->
//     direct sun is gated to zero inside the volume. If a door-open + sun
//     direction test is exposed later, return true from
//     vehGarageDoorSunlit() and the gate will open only on that proof.
//   * Shadowing inside the volume stays driven by the existing 2D faux-pass
//     bracket (interior_shadows.cpp / InteriorSun) and the exposure dampen.
//   * No toggling: the gate dwell-filters the volume edge (kGarageDwellMs)
//     and eases to its target with a wall-clock dt exponential, so entering
//     or leaving a garage never jumps the sun in one frame. legacyFaithful
//     bypasses the gate (gate == 1, upload byte-identical to vanilla path).
static const unsigned long kGarageDwellMs = 120;
static const float kGarageSunEaseRate = 4.0f;	// 1/s (tau = 0.25 s)
static bool s_garageVolInit = false;
static bool s_garageVolState = false;
static unsigned long s_garageVolChangedMs = 0;
static float s_garageSunGate = 1.0f;
static unsigned long s_garageGateLastMs = 0;
static int s_garageLastVolLogged = -1;
static int s_garageLastGateLogged = -1;
static unsigned long s_garageLastLogMs = 0;

static bool
vehGarageVolumeRaw(void)
{
	extern int *CGame__currArea;
	extern bool CCullZones__PlayerNoRain(void);
	const bool interior = CGame__currArea && *CGame__currArea != 0;
	if(interior)
		return false;
	return CCullZones__PlayerNoRain();
}

// Conservative door-sun test: no garage-door state/transform is reachable
// here, so the opening is treated as NOT sunlit (documented assumption).
static bool
vehGarageDoorSunlit(void)
{
	return false;
}

// Advance dwell + eased gate; returns gate in [0,1] (1 = full sun allowed,
// 0 = direct sun zeroed inside the garage volume).
static float
vehGarageSunGateUpdate(void)
{
	if(vehLegacyFaithful()){
		s_garageVolInit = false;
		s_garageVolState = false;
		s_garageVolChangedMs = 0;
		s_garageSunGate = 1.0f;
		s_garageGateLastMs = 0;
		return 1.0f;
	}
	const bool raw = vehGarageVolumeRaw() && !vehGarageDoorSunlit();
	const unsigned long now = GetTickCount();
	if(!s_garageVolInit){
		s_garageVolInit = true;
		s_garageVolState = raw;
		s_garageVolChangedMs = 0;
		s_garageSunGate = raw ? 0.0f : 1.0f;
		s_garageGateLastMs = now;
		return s_garageSunGate;
	}
	unsigned long dtMs = 0;
	if(now >= s_garageGateLastMs)
		dtMs = (unsigned long)(now - s_garageGateLastMs);
	if(dtMs > 100)
		dtMs = 100;	// clamp wall-clock jumps
	s_garageGateLastMs = now ? now : 1;
	if(raw != s_garageVolState){
		if(s_garageVolChangedMs == 0)
			s_garageVolChangedMs = now ? now : 1;
		if((unsigned long)(now - s_garageVolChangedMs) >= kGarageDwellMs){
			s_garageVolState = raw;
			s_garageVolChangedMs = 0;
		}
	}else{
		s_garageVolChangedMs = 0;
	}
	const float target = s_garageVolState ? 0.0f : 1.0f;
	const float dtSec = (float)dtMs * 0.001f;
	if(dtSec > 0.0f){
		const float k = 1.0f - expf(-kGarageSunEaseRate * dtSec);
		s_garageSunGate += (target - s_garageSunGate) * k;
	}
	if(s_garageSunGate < 0.0005f)
		s_garageSunGate = 0.0f;
	else if(s_garageSunGate > 0.9995f)
		s_garageSunGate = 1.0f;
	return s_garageSunGate;
}

static void
vehGarageSunReceipt(bool volState, float gate, int used, const float col[3])
{
	const int volI = volState ? 1 : 0;
	const int gateI = (gate <= 0.0f) ? 0 : ((gate >= 1.0f) ? 1 : 2);
	const bool changed = (volI != s_garageLastVolLogged) || (gateI != s_garageLastGateLogged);
	const unsigned long now = GetTickCount();
	const bool throttle = (s_garageLastLogMs == 0 || (unsigned long)(now - s_garageLastLogMs) >= 1000);
	if(!changed && !throttle)
		return;
	s_garageLastVolLogged = volI;
	s_garageLastGateLogged = gateI;
	s_garageLastLogMs = now ? now : 1;
	const char *usedStr = (used == 3) ? "pin" : ((used == 2) ? "hold" : ((used == 1) ? "live" : "zero"));
	dbglog("[GarageSun] vol=%d doorSun=0 gate=%.3f sun=(%.3f,%.3f,%.3f) used=%s",
		volI, gate, col[0], col[1], col[2], usedStr);
}

void
uploadLights(RwMatrix *lightmat)
{
	if(!lightmat){ uploadNoLights(); return; }

	// Use shared timecycle ambient (single source of truth for all pipelines)
	// This ensures vehicles get the same ambient as buildings and peds.
	// PBR floor applied so vehicles never drop to a black silhouette at night.
	// legacyFaithful (V1): upload the game's own ambient (pAmbient->color,
	// the value the game lighting chain set) instead of the timecycle chain
	// with its PBR floor; the 0.55 shelter dampening below is skipped too.
	RwRGBAReal tcAmbient;
	if(vehLegacyFaithful()){
		if(pAmbient)
			tcAmbient = pAmbient->color;
		else{
			tcAmbient.red = 0.0f;
			tcAmbient.green = 0.0f;
			tcAmbient.blue = 0.0f;
			tcAmbient.alpha = 0.0f;
		}
	}else{
		tcAmbient = GetTimecycleAmbientPBR();
	}
	// 0.85 scale is applied in GetTimecycleAmbient() for consistency
	// Receipt source is decided BEFORE the shelter dampening: the dampening
	// scales whatever the chain produced, so comparing afterwards would
	// report "timecyc" for a value that was exactly pAmbient.
	const char *ambSrc = vehParityAmbSource(tcAmbient);

	// Shelter dampening removed: CCullZones::PlayerNoRain() toggled between
	// frames during the cutscene taxi ride, alternately multiplying vehicle
	// ambient by 0.55 and flashing the whole car body bright/dark every few
	// frames. The timecycle ambient chain already handles interiors; keeping
	// ambient matched to buildings/peds keeps vehicle brightness stable.

	// Light-domain guard: the timecycle chain ends in floor/max stages, but a
	// corrupted timecycle or an ambient override can still carry NaN/negative/
	// overbright channels. Valid [0,1] ambient is uploaded bit-identical.
	vehSpecRangeFix3("ambient", tcAmbient.red, tcAmbient.green, tcAmbient.blue);
	// alpha is never written by GetTimecycleAmbient(); zero it so c4.w is not
	// indeterminate stack bytes (every VS declares ambient as float3 anyway).
	tcAmbient.alpha = 0.0f;

	// Upload timecycle ambient directly (not pAmbient)
	RwD3D9SetVertexShaderConstant(REG_ambient, &tcAmbient, 1);
	// Sun colour gated on rpLIGHTLIGHTATOMICS, exactly like vanilla PC
	// (CustomCarEnvMapPipeline's uploadLightCol) and the PS2 reference
	// (skygfx_original vehiclePipe.cpp uploadLightCol). The game clears the
	// flag in DeActivateDirectional(), and vanilla then uploads black; the
	// old Force kept the car sunlit while the world was not.
	//
	// Cutscene flicker guard: RenderFadingInBuildings (envmap.cpp) used to
	// leave the directional flag off, and cutscene entity-render pairs can
	// drop it for a single frame around the taxi draw. For non-legacyFaithful,
	// hold the last active sun for ONE off-frame so a spurious toggle does not
	// zero the sun (2x-dark flicker). A sustained intentional off (>1 frame)
	// still uploads zero. legacyFaithful keeps the vanilla gated path.
	bool sunActive = pDirect && (RpLightGetFlags(pDirect) & rpLIGHTLIGHTATOMICS);
	if(sunActive)
		s_vehSunHoldFrames = 1;
	bool forceSun = (!sunActive && !vehLegacyFaithful() && pDirect && s_vehSunHoldFrames > 0);
	RwUInt32 savedSunFlags = 0;
	if(forceSun){
		// Temporarily present the atomics flag so the existing gated upload
		// path reads the real pDirect colour/direction (identical to "live").
		// Restored immediately; no other code runs in between (single-threaded
		// render). Null/flag state already guarded above.
		savedSunFlags = RpLightGetFlags(pDirect);
		RpLightSetFlags(pDirect, savedSunFlags | rpLIGHTLIGHTATOMICS);
	}
	pipeUploadLightColor(pDirect, REG_directCol);
	vehGuardUploadedLightColor("sun", pDirect, REG_directCol);
	pipeUploadLightDirectionLocal(pDirect, lightmat, REG_directDir);
	if(forceSun){
		RpLightSetFlags(pDirect, savedSunFlags);
		s_vehSunHoldFrames--;
	}
	// Cutscene sun pin (intro-flash lane 3): re-upload the dwell-filtered
	// pinned colour over REG_directCol when the pin is active AND a real
	// (non-gated) sun colour went up. The vanilla gate itself is untouched -
	// a sustained flag-off still uploaded black above; only the colour of an
	// uploaded sun is pinned, so [VehSun]/[VehAmbient] report one `pin`
	// mode for the whole cutscene instead of alternating live/hold. The
	// latch only samples while a real colour was uploaded (gated-off draws
	// must not feed it). Compare-before-write: pin == live costs nothing.
	bool sunPin = false;
	if(pDirect && (sunActive || forceSun) && vehSunPinUpdate(pDirect->color)){
		float pin[4] = { s_vehSunPin.red, s_vehSunPin.green, s_vehSunPin.blue, 1.0f };
		if(pin[0] != pDirect->color.red || pin[1] != pDirect->color.green ||
		   pin[2] != pDirect->color.blue)
			RwD3D9SetVertexShaderConstant(REG_directCol, (void*)pin, 1);
		sunPin = true;
	}
	// Garage-volume sunlight gate (eased, see vehGarageSunGateUpdate): scale
	// the uploaded direct sun (pin or live/hold) down to zero inside the
	// garage volume unless the door opening is verified sunlit (conservative:
	// never verified here). gate == 1 leaves the register byte-identical.
	const float garageGate = vehGarageSunGateUpdate();
	const bool sunUploaded = pDirect && (RpLightGetFlags(pDirect) & rpLIGHTLIGHTATOMICS);
	const bool sunHeld = forceSun; // flag was off but we forced a 1-frame hold
	if(garageGate < 1.0f){
		float base[3] = { 0.0f, 0.0f, 0.0f };
		if((sunUploaded || sunHeld) && pDirect){
			if(sunPin){
				base[0] = s_vehSunPin.red;
				base[1] = s_vehSunPin.green;
				base[2] = s_vehSunPin.blue;
			}else{
				base[0] = vehSpecRangeSanitize(pDirect->color.red);
				base[1] = vehSpecRangeSanitize(pDirect->color.green);
				base[2] = vehSpecRangeSanitize(pDirect->color.blue);
			}
		}
		float gated[4] = {
			base[0] * garageGate,
			base[1] * garageGate,
			base[2] * garageGate,
			1.0f
		};
		RwD3D9SetVertexShaderConstant(REG_directCol, gated, 1);
	}
	for(int i = 0; i < 6; i++){
		// Null-guard the extra-light slot as well as the count: the array and
		// its entries are game-owned globals and a count/pointer mismatch must
		// read as "no light" (zero upload), not fault.
		RpLight *lx = (pExtraDirectionals && i < NumExtraDirLightsInWorld)
			? pExtraDirectionals[i] : NULL;
		if(lx && RpLightGetType(lx) == rpLIGHTDIRECTIONAL){
			pipeUploadLightColor(lx, REG_directCol+i+1);
			vehGuardUploadedLightColor("xdir", lx, REG_directCol+i+1);
			pipeUploadLightDirectionLocal(lx, lightmat, REG_directDir+i+1);
		}else{
			pipeUploadZero(REG_directCol+i+1);
			pipeUploadZero(REG_directDir+i+1);
		}
	}

	// Receipt: the sun value as uploaded. When held, report the actual
	// (forced) pDirect colour; when gated-off, zero; when the cutscene pin
	// re-uploaded its own colour, report the PINNED value (what the shader
	// actually receives); inside the garage volume the reported value is
	// scaled by the eased garage gate (what the shader actually receives).
	float sun[3] = { 0.0f, 0.0f, 0.0f };
	if((sunUploaded || sunHeld) && pDirect){
		sun[0] = vehSpecRangeSanitize(pDirect->color.red);
		sun[1] = vehSpecRangeSanitize(pDirect->color.green);
		sun[2] = vehSpecRangeSanitize(pDirect->color.blue);
	}
	if(sunPin){
		sun[0] = s_vehSunPin.red;
		sun[1] = s_vehSunPin.green;
		sun[2] = s_vehSunPin.blue;
	}
	sun[0] *= garageGate;
	sun[1] *= garageGate;
	sun[2] *= garageGate;
	{
		int used = sunPin ? 3 : (sunHeld ? 2 : (sunUploaded ? 1 : 0));
		vehSunReceipt(sunActive ? 1 : 0, used, sun);
		vehGarageSunReceipt(s_garageVolState, garageGate, used, sun);
		// [VehAmbient] transition receipt: interior/exterior/cutscene consistency.
		// Bounded (32), transition-only + first, throttled to avoid spam.
		extern int* CGame__currArea;
		extern RwRGBAReal PipelineAmbientFrozenGameAmbient(void);
		static int s_vehAmbReceiptCount = 0;
		static int s_vehAmbLastInterior = -1;
		static int s_vehAmbLastSunUsed = -1;
		static float s_vehAmbLastFinalR = -999.0f;
		static unsigned long s_vehAmbLastMs = 0;
		const bool interiorNow = (CGame__currArea && *CGame__currArea != 0);
		const int interiorI = interiorNow ? 1 : 0;
		float dFin = tcAmbient.red - s_vehAmbLastFinalR; if(dFin < 0.0f) dFin = -dFin;
		const bool changed = (s_vehAmbLastInterior != interiorI) || (s_vehAmbLastSunUsed != used) || (dFin > 0.02f);
		const unsigned long nowMs = GetTickCount();
		const bool first = (s_vehAmbLastMs == 0);
		if(s_vehAmbReceiptCount < 32 && (changed || first)){
			const bool timeOk = first || ((unsigned long)(nowMs - s_vehAmbLastMs) >= 250)
				|| (s_vehAmbLastInterior != interiorI) || (s_vehAmbLastSunUsed != used);
			if(timeOk){
				const RwRGBAReal gameAmb = PipelineAmbientFrozenGameAmbient();
				const float floorVal = (config ? config->pbrAmbientFloor : 0.0f);
				const char *path = "modern";
				if(config && config->vehiclePipe == CAR_GTAIV) path = "iv";
				s_vehAmbLastInterior = interiorI;
				s_vehAmbLastSunUsed = used;
				s_vehAmbLastFinalR = tcAmbient.red;
				s_vehAmbLastMs = nowMs ? nowMs : 1;
				s_vehAmbReceiptCount++;
				const char *usedStr = (used == 3) ? "pin" : ((used == 2) ? "hold" : ((used == 1) ? "live" : "zero"));
				dbglog("[VehAmbient] #%d int=%d final=(%.3f,%.3f,%.3f) gameFrozen=(%.3f,%.3f,%.3f) sunFlag=%d sun=%s(%.3f,%.3f,%.3f) floor=%.2f src=%s path=%s",
					s_vehAmbReceiptCount, interiorI,
					tcAmbient.red, tcAmbient.green, tcAmbient.blue,
					gameAmb.red, gameAmb.green, gameAmb.blue,
					sunActive ? 1 : 0, usedStr, sun[0], sun[1], sun[2],
					floorVal, ambSrc, path);
			}
		}
		// [VehAmbientSum] (intro-flash lane 3): 2 s cutscene window summary
		// proving the uploaded ambient/sun stopped alternating (plan
		// acceptance: flips=0 per stable window, sun=pin every sample).
		// Only while the cutscene gate is on, only from an actual vehicle
		// draw (activity-gated), capped at 24 lines - quiet outside
		// cutscenes, bounded inside.
		{
			static unsigned long s_vasMs = 0;
			static int s_vasLogged = 0;
			static float s_vasMin = 0.0f, s_vasMax = 0.0f;
			static float s_vasPrev[3] = { -999.0f, -999.0f, -999.0f };
			static unsigned s_vasFlips = 0;
			if(CutsceneLight_GateActive()){
				if(s_vasPrev[0] > -900.0f &&
				   (tcAmbient.red != s_vasPrev[0] || tcAmbient.green != s_vasPrev[1] ||
				    tcAmbient.blue != s_vasPrev[2]))
					++s_vasFlips;
				if(s_vasMs == 0){
					s_vasMin = s_vasMax = tcAmbient.red;
				}else{
					if(tcAmbient.red < s_vasMin) s_vasMin = tcAmbient.red;
					if(tcAmbient.red > s_vasMax) s_vasMax = tcAmbient.red;
				}
				s_vasPrev[0] = tcAmbient.red;
				s_vasPrev[1] = tcAmbient.green;
				s_vasPrev[2] = tcAmbient.blue;
				const unsigned long nowV = GetTickCount();
				if(s_vasMs == 0){
					s_vasMs = nowV ? nowV : 1;
				}else if(s_vasLogged < 24 && (unsigned long)(nowV - s_vasMs) >= 2000){
					s_vasMs = nowV;
					s_vasLogged++;
					dbglog("[VehAmbientSum] n=%d/24 window=2s final=[%.3f..%.3f] flips=%u sun=%s pinAdopts=%u",
						s_vasLogged, s_vasMin, s_vasMax, s_vasFlips,
						(used == 3) ? "pin" : ((used == 2) ? "hold" : ((used == 1) ? "live" : "zero")),
						s_vehSunPinAdopts);
					s_vasFlips = 0;
					s_vasMin = s_vasMax = tcAmbient.red;
				}
			}else{
				// Gate released: re-arm the window for the next cutscene.
				s_vasMs = 0;
				s_vasPrev[0] = -999.0f;
				s_vasFlips = 0;
			}
		}
	}
	vehParityReceipt(tcAmbient, ambSrc, sun);
}

void
uploadNoLights(void)
{
	static float black[4*(1+2*7)] = { 0.0f };
	RwD3D9SetVertexShaderConstant(REG_ambient, black, 1+2*7);
}
// ---------------------------------------------------------------------------
// Untextured-material fallback (NEO parity: neoCarpipe's stage-0 bind).
// A material with no texture, or a texture whose raster was never attached,
// has nothing to sample. Binding it as-is leaves stage 0 on the previous
// mesh's texture (or NULL), and a black material colour then multiplies the
// whole surface to pure black - the "black car body" defect class. Bind the
// game's white texture and feed the shading math a neutral white colour
// instead. The material itself is shared/const from the atomic: never write
// to it, always substitute at the consumption site. Alpha is preserved so the
// blend/alpha decisions still see the real material value.
bool vehMaterialTexMissing(const RpMaterial *m)
{
	return m == NULL || m->texture == NULL || m->texture->raster == NULL;
}

RwTexture *vehMaterialTexture(const RpMaterial *m)
{
	if(vehMaterialTexMissing(m))
		return gpWhiteTexture;
	return m->texture;
}

// ---- carcols paint substitution -------------------------------------------
// CVehicleModelInfo::ms_currentCol (0xB4E3F0, uint8[4]) holds the carcols
// indices of the vehicle currently being rendered; the game rewrites it per
// draw (CVehicleModelInfo::SetVehicleColour). CVehicleModelInfo::
// ms_vehicleColourTable (0xB4E480) is the parsed carcols.dat table
// (CRGBA[128]). The render callbacks only receive material/instance data - no
// CVehicle pointer - so this global pair is the colour source reachable from
// this call path. Layouts/addresses: plugin-sdk CVehicleModelInfo.cpp.
enum { VEHICLE_CARCOLS_COUNT = 128 };	// ms_vehicleColourTable entries
static const unsigned char *const vehCurrentCol = (const unsigned char *)0xB4E3F0;
static const RwRGBA *const vehColourTable = (const RwRGBA *)0xB4E480;

// veh_shaders.cpp (the header that would normally declare it is outside this
// change's write scope)
// Declared in veh_shaders.cpp; extern here so vehicle_specular.cpp compiles
// without including the extras header.
extern int VehShaders_ClassifyPaintMarker(unsigned int rgb, int *outIdx);

// Bounded receipt: first 10 distinct markers per session, keyed on the packed
// marker colour (same bound style as the [PaintMark] receipt in veh_shaders.cpp).
enum { PAINT_SUBST_RECEIPT_MAX = 10 };
static unsigned int paintSubstLogged[PAINT_SUBST_RECEIPT_MAX];
static int paintSubstLoggedCount = 0;

static void
paintSubstReceipt(unsigned int marker, int idx, const RwRGBA &c, bool vs)
{
	// The marker is a 24-bit packed RGB, so the top bit is free to keep the PS
	// and VS paths apart without growing the 10-entry budget: each (marker,
	// path) pair logs once, shared across both callers.
	const unsigned int key = marker | (vs ? 0x80000000u : 0u);
	if(paintSubstLoggedCount >= PAINT_SUBST_RECEIPT_MAX)
		return;
	for(int i = 0; i < paintSubstLoggedCount; i++)
		if(paintSubstLogged[i] == key)
			return;
	paintSubstLogged[paintSubstLoggedCount++] = key;
	dbglog("[PaintSubst] marker=0x%08X idx=%d carcols=(%d,%d) -> rgb=(%d,%d,%d) vs=%d",
	       marker, idx, (int)vehCurrentCol[0], (int)vehCurrentCol[1],
	       (int)c.red, (int)c.green, (int)c.blue, vs ? 1 : 0);
}

// Paint-marker materials carry a sentinel colour, not a real one: the renderer
// replaces it with the vehicle's carcols colour. Only the BODY markers carry a
// carcols index (classifier contract, veh_shaders.cpp: idx = -1 for light/other
// markers), so idx >= 0 is the BODY test without duplicating the classifier's
// private enum here. Light-path markers keep their raw colour. Shared by the PS
// colour path (vehEffectiveMatColor) and the VS c19 upload (vehUploadMatCol) so
// the table is read in exactly one place. Returns true when the colour was
// substituted.
static bool
vehPaintSubstitute(RwRGBA &c, bool vs)
{
	// legacyFaithful (V3): skip the carcols paint-marker substitution; the
	// material colour is used untouched. Default (legacyFaithful=0) is
	// unchanged.
	if(vehLegacyFaithful())
		return false;
	const unsigned int rgb = (unsigned int)c.red |
	                         ((unsigned int)c.green << 8) |
	                         ((unsigned int)c.blue << 16);
	int idx = -1;
	VehShaders_ClassifyPaintMarker(rgb, &idx);
	if(idx < 0)
		return false;
	// carcols pair bounds first (primary/secondary), then the table bounds:
	// ms_currentCol is uint8, the table has 128 entries.
	const int slot = (idx > 1) ? 1 : idx;
	int cc = vehCurrentCol[slot];
	if(cc >= VEHICLE_CARCOLS_COUNT)
		cc = VEHICLE_CARCOLS_COUNT - 1;
	const RwRGBA paint = vehColourTable[cc];
	c.red = paint.red;
	c.green = paint.green;
	c.blue = paint.blue;
	// alpha stays the material's: the marker's alpha 16 is a slot tag the blend
	// policy reads, not a colour.
	paintSubstReceipt(rgb, idx, c, vs);
	return true;
}

RwRGBA vehEffectiveMatColor(const RpMaterial *m)
{
	RwRGBA c = { 255, 255, 255, 255 };
	if(m == NULL)
		return c;
	c = m->color;
	const bool substituted = vehPaintSubstitute(c, false);
	// A BODY marker's substituted carcols colour is the real paint colour:
	// never overwrite it with the neutral white fallback (that would paint
	// an untextured paint panel white instead of the car's colour). Only an
	// untextured material with no paint substitution takes white.
	if(!substituted && vehMaterialTexMissing(m)){
		c.red = 255;
		c.green = 255;
		c.blue = 255;
	}
	return c;
}

// pipeUploadMatCol() reads the material colour verbatim; an untextured black
// material would still upload black, and a paint marker's sentinel tint would
// still multiply the carcols colour the PS now substitutes. Re-upload when the
// colour changes: BODY markers get the carcols colour (white if nothing can be
// substituted), untextured materials get white, everything else keeps the
// exact old upload. Alpha is preserved on every path.
void vehUploadMatCol(RwUInt32 flags, RpMaterial *m, int loc)
{
	// Null guard must precede pipeUploadMatCol(): with MODULATEMATERIALCOLOR
	// set it dereferences m->color. A NULL material has nothing to modulate,
	// so upload white (identical to the non-modulate branch).
	if(m == NULL){
		RwRGBAReal white = { 1.0f, 1.0f, 1.0f, 1.0f };
		RwD3D9SetVertexShaderConstant(loc, &white, 1);
		return;
	}
	pipeUploadMatCol(flags, m, loc);
	if(!(flags & rpGEOMETRYMODULATEMATERIALCOLOR))
		return;
	RwRGBA c = m->color;
	const bool substituted = vehPaintSubstitute(c, true);
	const bool texMissing = vehMaterialTexMissing(m);
	// Keep the substituted carcols colour on a paint marker even when the
	// texture is missing; white is only for untextured non-paint materials.
	if(texMissing && !substituted){
		c.red = 255;
		c.green = 255;
		c.blue = 255;
	}
	if(substituted || texMissing){
		RwRGBAReal col;
		RwRGBARealFromRwRGBA(&col, &c);
		RwD3D9SetVertexShaderConstant(loc, &col, 1);
	}
}

// Material common setup: alpha check, texture, matcol, surfProps
// Returns false if alpha==0 (skip this mesh)
bool vehiclePipe_setupMaterial(RxD3D9InstanceData *inst, RwUInt32 flags,
	RpMaterial **outMaterial, RwBool *outAlpha)
{
	if(!outMaterial || !outAlpha)
		return false;
	*outMaterial = inst ? inst->material : NULL;
	// material is not guaranteed: the Specular cb already skips NULL meshes
	// before calling this, proving it can happen - never deref it here.
	if(!*outMaterial)
		return false;
	if((*outMaterial)->color.alpha == 0)
		return false;
	RwTexture *diffuseTex = vehMaterialTexture(*outMaterial);
	pipeSetTexture(diffuseTex, 0);
	// Same [VehSamp] guard the PBR path runs at its s0 bind
	// (vehDedupeTexture): this legacy entry point binds s0 outside the dedupe
	// tracker, and the stage sampler is inherited from the last pass that ran
	// (Im2D/HUD sprites force POINT -> blocky paint). gpWhiteTexture can be
	// NULL (pedwhite docs), so never deref the fallback blindly.
	vehPaintSamplerGuard(0, diffuseTex ? diffuseTex->name : NULL);
	*outAlpha = inst->vertexAlpha != 0 || (*outMaterial)->color.alpha != 255;
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)*outAlpha);
	// Layer-(2) mirror. RwRenderStateSet only touches the rw cache (L1); when
	// the cache already held the target the set no-ops entirely and layer (2)
	// stays at the Switch's forced FALSE baseline (pipeEnterAlphaMode sets
	// D3DRS_ALPHABLENDENABLE=FALSE through L2 at pipelinecommon.cpp:1120).
	// D3D9RenderDual gates its dual pass on RwD3D9GetRenderState(
	// D3DRS_ALPHABLENDENABLE) (main.cpp:165), so a desynced L2 skips the pass
	// and the mesh draws unblended — the opaque black rotor. Force the driver
	// cache; the applied[] flush then reaches the device at draw time.
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, *outAlpha ? TRUE : FALSE);
	// [CopTrim] fix: near-white body material without a paint marker is
	// unpainted trim (wheel arches/pillars/bezels/bumper trim on copcarla/taxi).
	// Upload neutral white matCol so paint substitution doesn't apply. Keep REAL
	// ambient/diffuse: the modern PBR path (EnvPBR) overwrites surfProps and
	// zeroes envEff for unpainted trim itself, while the IV/PS2/simple paths
	// have no env/IBL composite to suppress - dimming to 10% made them near-black
	// (LSPD cruiser pillars/trim in IV preset). Specular stays 0 (matte).
	if(isNearWhiteBodyMaterialWithoutPaintMarker(*outMaterial)){
		// Upload neutral white material colour so the paint substitution
		// / carcols path does not apply (there is no marker to substitute).
		// The material colour itself stays as-is for the alpha/blend decision.
		RwRGBAReal white = { 1.0f, 1.0f, 1.0f, 1.0f };
		RwD3D9SetVertexShaderConstant(REG_matCol, &white, 1);
		float matteSurfProps[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		// Keep real ambient/diffuse (see comment above); only specular is matte.
		matteSurfProps[0] = (*outMaterial)->surfaceProps.ambient;
		matteSurfProps[1] = 0.0f;
		matteSurfProps[2] = (*outMaterial)->surfaceProps.diffuse;
		// Prelit flag
		matteSurfProps[3] = flags & rpGEOMETRYPRELIT ? 1.0f : 0.0f;
		// Domain guard (clamp to [0,1] valid range)
		vehSpecRangeFix3("coptrim_c20", matteSurfProps[0], matteSurfProps[1], matteSurfProps[2]);
		RwD3D9SetVertexShaderConstant(REG_surfProps, matteSurfProps, 1);
		// Log this draw once per process
		const unsigned int key = ((unsigned int)(*outMaterial)->color.red << 24) |
		                         ((unsigned int)(*outMaterial)->color.green << 16) |
		                         ((unsigned int)(*outMaterial)->color.blue << 8);
		if(!copTrimAlreadyLogged(key))
			copTrimReceipt(key);
	}else{
		vehUploadMatCol(flags, *outMaterial, REG_matCol);
		// Zero-init: [1] (the y/"spec" slot of the c20 contract documented at the
		// Env cb ~:1576) was never assigned below, so it uploaded raw stack
		// garbage to VS c20.y on every PS2/PC/Specular/mobile mesh. The Env cb
		// establishes the convention (memset(&surfProps,0,...) before its named
		// fills) — zero is the neutral value, and nothing the Switch binds reads
		// y today (vehiclePipeVS reads .x/.z/.w, mobile/vehicleVS read .z/.w),
		// so this can only ever remove an undefined value, never change output.
		float surfProps[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		surfProps[0] = (*outMaterial)->surfaceProps.ambient;
		surfProps[2] = (*outMaterial)->surfaceProps.diffuse;
		surfProps[3] = flags & rpGEOMETRYPRELIT ? 1.0f : 0.0f;
		// Light/spec domain guard on the two material scales (valid 0..1 values
		// pass through bit-identical; NaN/negative/overbright clamp + receipt).
		vehSpecRangeFix3("c20", surfProps[0], surfProps[2], surfProps[1]);
		RwD3D9SetVertexShaderConstant(REG_surfProps, surfProps, 1);
	}
	return true;
}


// This re-implementation of the original code is perhaps a bit too slavish
void
SetupMaterial_Xbox(RpMaterial *material, RwBool lighting, RwUInt32 flags, RwBool blownUp, float specularity)
{
	if(!material)
		return;
	static RwRGBA white = { 255, 255, 255, 255 };
	RwRGBA matColor;
	RwSurfaceProperties surf = material->surfaceProps;

	surf.specular = specularity;
	if(lighting && flags & rpGEOMETRYLIGHT){
		if(flags & rpGEOMETRYMODULATEMATERIALCOLOR)
			matColor = vehEffectiveMatColor(material);
		else
			matColor = white;
	}else{
		matColor = white;
		surf.ambient = 1.0f;
		surf.diffuse = 1.0f;
		surf.specular = 0.0f;
	}

	if(blownUp){
		surf.diffuse *= 0.1f;
		surf.ambient *= 0.1f;
		surf.specular = 0.0f;
	}

	RwRGBAReal color;
	RwRGBARealFromRwRGBA(&color, &matColor);
	RwD3D9SetVertexShaderConstant(LOC_matCol, (void*)&color, 1);
	// c26 surfProps — contract slot order (see "c20 SURFPROPS CONTRACT" at the
	// top of vehiclePipe.cpp): {x:ambient, y:spec, z:diffuse, w:prelit}, exactly what
	// main_xboxCar reads (surfProps_xb.x = ambient, .y = spec, .z = diffuse).
	// Write the float4 BY NAME. The old raw `&surf` upload mapped slots through
	// RwSurfaceProperties' MEMORY layout (the SDK field order is {ambient,
	// specular, diffuse} — external/d3d9/rwplcore.h:1492; NOT the "ambient,
	// diffuse, specular" order the doxygen prose and buildingPipe.cpp:70
	// suggest) and read 4 bytes past the 3-float struct for .w (stack garbage).
	// Under the mis-read order the upload lands diffuse at .y and specular at
	// .z — the diffuse/specular swap vs main_xboxCar. Name-based slots make the
	// mapping layout-proof: writer and reader agree unconditionally.
	float surfProps[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	surfProps[0] = surf.ambient;
	surfProps[1] = surf.specular;	// = specularity, or 0 on the unlit/blownUp paths
	surfProps[2] = surf.diffuse;
	surfProps[3] = flags & rpGEOMETRYPRELIT ? 1.0f : 0.0f;	// contract .w (unread by main_xboxCar)
	// Spec/light domain guard: main_xboxCar multiplies the Blinn spec term by
	// c26.y and scales ambient/diffuse by c26.x/.z; NaN there blacks the mesh,
	// a negative spec subtracts light, >1 over-brightens. Valid values are
	// uploaded bit-identical.
	vehSpecRangeFix3("c26", surfProps[0], surfProps[1], surfProps[2]);
	RwD3D9SetVertexShaderConstant(LOC_surfProps, surfProps, 1);
}

// Mirror of pipelinecommon.cpp's file-static LiftAmbientToFloor(): additive
// Rec.709 luminance lift, per channel clamped at 1. Local copy because that
// helper is static to its translation unit and this is the only other ambient
// upload that needs it. A floor only raises, so it can never darken a draw.
void
VehLiftAmbientToFloor(RwRGBAReal &c, float floorLum)
{
	// Ordered test also rejects a NaN floor (floorLum <= 0 is false for NaN).
	if(!(floorLum > 0.0f))
		return;
	// Sanitize before the luminance test: a NaN channel made lum NaN, so the
	// floor's min(c + add, 1.0) drove every channel to 1.0 (white overbright);
	// a negative channel survived the additive lift. Valid values unchanged.
	vehSpecRangeFix3("floor", c.red, c.green, c.blue);
	const float lum = 0.2126f*c.red + 0.7152f*c.green + 0.0722f*c.blue;
	if(lum >= floorLum)
		return;
	const float add = floorLum - lum;
	c.red   = min(c.red   + add, 1.0f);
	c.green = min(c.green + add, 1.0f);
	c.blue  = min(c.blue  + add, 1.0f);
}
