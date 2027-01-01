#include "skygfx.h"
#include "neo.h"
#include "brdfLibrary.h"
#include "zstate.h"
#include "vehicle_state.h"
#include "vehicle_env.h"
#include "vehicle_specular.h"
#include "vehicle_glass.h"
#include "vehicle_system.h"	// ONE vehicle resolver (docs/reports/vehicle-unification.md)
#include "depthPrepass.h"
#include "sunShadow.h"		// sun-map caster batch (shadow overhaul lane)
#include "texalpha.h"

extern void *Glass_Vehicle;
extern void *Rubber_Vehicle;
extern void *Rubber_Vehicle_Modern;
extern int GetVehicleEraByID(int modelID);
extern float &CWeather__WetRoads;	// buildingPipe.cpp — 0..1 rain/wetness for the PS c20.z wet term
// vehicle_glass.cpp's lens helpers and veh_shaders.cpp's LensPolicy query are
// the entry points this callback consumes. Their headers are another lane's
// files, so they are declared here (same signatures as the definitions).
void vehLensGlassTint(int modelID, float *r, float *g, float *b, float *strength);
void vehLensLightTint(int modelID, bool isTaillight, float *r, float *g, float *b,
	float *lightBoost);
// TOD night factor + geometry-side probe, both defined in vehicle_glass.cpp
// (final-fixes-approval §3a). The factor is the ONE owner of the night law for
// the lens boost ([VehLightTod] below reports the same value the upload used);
// the probe returns the classifier's geoLightSide (+1 head, -1 tail, 0
// unknown), cached per (material, geometry).
float vehLightNightK(void);
int vehLightSideProbe(RpAtomic *atomic, const RpMaterial *material);
extern int VehShaders_GetLensPolicy(int modelID);
extern const char *VehShaders_GetLensPolicyName(int modelID);
extern bool IsVehicleCopByID(int modelID);	// vehicles.cpp
extern bool IsVehicleTaxiByID(int modelID);	// vehicles.cpp
extern int VehShaders_ClassifyPaintMarker(unsigned int rgb, int *outIdx);	// veh_shaders.cpp
// Cabin/interior surface predicate - defined in vehicle_glass.cpp (same
// predicate the glass classifier vetoes on; docs/reports/vehicle-cabin-dark.md).
extern bool vehNameIsCabin(const char *n);

static inline bool vehFinite(float v);   // defined below (finite-value filters)

// ---------------------------------------------------------------------------
// Vehicle headlight emitter (vehicle-lamp-lighting).
//
// SA never registers vehicle headlights in CPointLights: the vanilla headlight
// "pool" is a flat CShadows decal on the ground plane, so a car's headlights
// only ever exist on asphalt and never on the paint of the car parked next to
// it. Every vehicle whose headlight lens is drawn at night therefore submits
// ONE point light at its front bumper into the Forward+ cluster
// (ForwardPlus_SubmitVehicleLight), which the next frame's CollectLights
// appends after the game's own lamps. The light is vehicle-domain only
// (intensity 0 -> the building/road upload drops it), so the accepted
// road/building look does not move.
//
// Bounded and defensive: night-only (vehLightNightK >= 0.10, the same TOD law
// the lens boost uses), keyed on the vehicle clump so the left/right lens
// meshes collapse to one light, SEH-free pure reads of the clump frame LTM
// (null-guarded, length-guarded, 1e-6 fallbacks), no game-struct access.
static void
vehSubmitHeadlightEmitter(RpAtomic *atomic, int side, float nightK)
{
	// Crash 2027-01-01_145118 (EIP=0x8D, night, VEH[1] AV READ fault=0x8D):
	// this emitter reads game-owned clump/frame/LTM pointers during the
	// vehicle draw. The null checks below reject the obvious bad cases, but a
	// dangling clump/frame (or a transiently corrupt atomic) would still
	// dereference garbage inside the RW macros / RwFrameGetLTM wrapper and can
	// manifest as an arbitrary control-flow fault. SEH-fence the whole submit
	// so a bad frame never takes down the game; the feature is opportunistic
	// (one extra cluster light) and must never be a crash source.
	if(!atomic) return;
	if(!(nightK >= 0.10f)) return;      // daylight: traffic runs with lights off
	if(side == -1) return;              // tail lens: no forward spill
	if(!config || !config->forwardPlusEnable) return; // cluster is the only consumer
	__try {
		// Sanity-range the pointer before the first deref. Valid RW heap
		// objects live well above the first 64K; a small integer (e.g. 0x8D)
		// is never a real atomic/clump/frame.
		if((unsigned int)atomic < 0x10000) return;
		RpClump *clump = RpAtomicGetClump(atomic);
		if(!clump || (unsigned int)clump < 0x10000) return;
		RwFrame *vf = RpClumpGetFrame(clump);
		if(!vf || (unsigned int)vf < 0x10000) return;
		RwMatrix *ltm = RwFrameGetLTM(vf);
		if(!ltm || (unsigned int)ltm < 0x10000) return;
		// RW model axes: SA vehicle model space faces +Y (vehicle_glass.cpp:505),
		// so world forward = ltm->up and world up = ltm->at.
		float fx = ltm->up.x, fy = ltm->up.y, fz = ltm->up.z;
		if(!vehFinite(fx) || !vehFinite(fy) || !vehFinite(fz)) return;
		float fl = sqrtf(fx*fx + fy*fy + fz*fz);
		if(!(fl > 1e-6f) || !(fl < 1e6f)) return;
		fx /= fl; fy /= fl; fz /= fl;
		float ux = ltm->at.x, uy = ltm->at.y, uz = ltm->at.z;
		float ul = vehFinite(ux) && vehFinite(uy) && vehFinite(uz)
		         ? sqrtf(ux*ux + uy*uy + uz*uz) : 0.0f;
		if(ul > 1e-6f && ul < 1e6f){ ux /= ul; uy /= ul; uz /= ul; }
		else { ux = 0.0f; uy = 0.0f; uz = 1.0f; }
		if(!vehFinite(ltm->pos.x) || !vehFinite(ltm->pos.y) || !vehFinite(ltm->pos.z))
			return;
		// Front bumper, slightly above the vehicle origin (pos is at ground level).
		const float x = ltm->pos.x + fx * 2.4f + ux * 0.70f;
		const float y = ltm->pos.y + fy * 2.4f + uy * 0.70f;
		const float z = ltm->pos.z + fz * 2.4f + uz * 0.70f;
		// Warm-white headlight, brightness follows the same TOD factor the lens
		// boost uses (0.55 day-lens .. 1.0 full night) and is uniform for every
		// model - no per-model special case.
		float scale = 0.55f + 0.45f * (nightK < 1.0f ? nightK : 1.0f);
		const float er = 0.90f * scale, eg = 0.86f * scale, eb = 0.70f * scale;
		ForwardPlus_SubmitVehicleLight(clump, x, y, z, fx, fy, fz, 16.0f, er, eg, eb);

		static int s_submits = 0;
		s_submits++;
		if(dbglog_throttle("vehlamp")){
			dbglog("[VehLamp] submits=%d gain=%.1f nightK=%.2f radius=%.1f col=(%.2f,%.2f,%.2f)",
				s_submits, VEH_CLUSTER_LAMP_GAIN, nightK, 16.0f, er, eg, eb);
			s_submits = 0;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		static int s_bad = 0;
		if(++s_bad <= 4)
			dbglog("[VehLamp] submit SEH-fenced (bad clump/frame) count=%d", s_bad);
	}
}

// ---- finite-value filters for shader constants ----------------------------
// Same idiom as buildingPipe.cpp (bldFinite/bldFiniteOr0) and
// pipeline_lights.cpp: NaN fails the self-compare, +/-Inf fails the FLT_MAX
// bound. Valid finite inputs pass through bit-identical so the default path
// never changes; only a garbage game/config float is folded to a defined
// value instead of poisoning a whole shading term (NaN renders black in
// SM3.0).
static inline bool
vehFinite(float v)
{
	return v == v && v <= 3.402823466e+38f && v >= -3.402823466e+38f;
}
static inline float
vehFiniteOr0(float v)
{
	return vehFinite(v) ? v : 0.0f;
}
static bool
vehFloatsFinite(const float *v, int n)
{
	for(int i = 0; i < n; i++)
		if(!vehFinite(v[i]))
			return false;
	return true;
}
// Replace every non-finite entry with the caller's neutral fallback.
static void
vehSanitizeFloats(float *v, int n, float fallback)
{
	for(int i = 0; i < n; i++)
		if(!vehFinite(v[i]))
			v[i] = fallback;
}
// Wetness (PS c20.z): finite + [0,1] clamp, same policy as buildingPipe.cpp.
static inline float
vehWetClamp(float v)
{
	if(!vehFinite(v))
		return 0.0f;
	if(v < 0.0f)
		return 0.0f;
	if(v > 1.0f)
		return 1.0f;
	return v;
}
// 4x4 uploaded matrix guard: a non-finite matrix (corrupted frame LTM /
// composed transform) is replaced by the zero matrix (defined, no NaN) —
// the same fallback buildingPipe.cpp uses for a bad world matrix.
static void
vehSanitizeMatrix16(float *m)
{
	if(!vehFloatsFinite(m, 16)){
		memset(m, 0, 16 * sizeof(float));
		if(dbglog_throttle("veh_mat_nan"))
			dbglog("[VEHICLE] non-finite uploaded matrix -> zero fallback");
	}
}
// 12-float (3x4) env/spec matrix guard -> identity fallback.
static void
vehSanitizeMatrix12(float *m)
{
	if(vehFloatsFinite(m, 12))
		return;
	memset(m, 0, 12 * sizeof(float));
	m[0] = m[4] = m[8] = 1.0f;
	if(dbglog_throttle("veh_mat12_nan"))
		dbglog("[VEHICLE] non-finite 3x4 uploaded matrix -> identity fallback");
}

// ===========================================================================
// c20 SURFPROPS CONTRACT (vehicle pipe) — SINGLE SOURCE OF TRUTH.
// (Finding #4: every upload site and every consumer, in one place.)
//
// VS domain (vertex constants, REG_surfProps = c20):
//     x = surfaceProps.ambient   -> surfAmb    (ambient scale)
//     y = SPEC SLOT              -> see ".y semantics" below
//     z = surfaceProps.diffuse   -> surfDiff   (directional-light scale)
//     w = prelit flag            -> isPrelit / surfPrelight
//                                   (1.0 iff flags & rpGEOMETRYPRELIT else 0.0)
//
// UPLOAD SITES (all four):
//   1. vehiclePipe_setupMaterial()  float4 {amb, 0, diff, prelit}
//      — PS2 / PC / Specular / mobile callbacks (callers :673/:925/:1475).
//   2. leeds cb                     same slots after the ambient clamp (:1351).
//   3. Env cb (CAR_MODERN / PBR)    by-name struct {ambient, specular,
//      diffuse, prelight} declared :1595, filled at :1752 (prelight) and per
//      mesh at :1858 (glass) / :1924 (rubber) / :2085 (opaque). The SAME
//      float4 is mirrored to PS c0 only where the bound PS declares it
//      (rubber); the glass/opaque PS mirrors were dead and are gone.
//   4. Xbox cb (SetupMaterial_Xbox)   float4 {amb, spec, diff, prelit} built
//      BY NAME at :1096 — its LOC_ map keeps surfProps at c26 (LOC_matCol=20 /
//      LOC_surfProps=26, see :1048), but the SLOT MEANINGS above are shared
//      with c20. Never upload the raw RwSurfaceProperties struct: its memory
//      layout is {ambient, specular, diffuse} (external/d3d9/rwplcore.h:1492 —
//      NOT the "ambient, diffuse, specular" the doxygen prose and
//      buildingPipe.cpp:70 suggest), so a raw upload maps slots through the
//      struct layout and reads 4 bytes past the 3-float struct for .w.
//
// CONSUMERS:
//   vehiclePipeVS.hlsl main_vehicle, main_vehiclePBR, main_mobileVehicle:
//      surfAmb = .x, surfDiff = .z, isPrelit/surfPrelight = .w. None reads .y.
//      (main_vehiclePBR additionally reads the separate VS c28.x
//       vehPrelightFallback — the non-prelit lit-colour floor.)
//   main_xboxCar (a DIFFERENT shader object): c20 is matCol_xb and its
//      surfProps live at c26 (surfProps_xb) — do not reconcile the REGISTER
//      maps, but the slot MEANINGS are the same contract: .x = ambient scale,
//      .y = spec scale (the ONE live spec consumer in the file), .z =
//      diffuse/light scale. It reads no .w; the prelit flag is written there
//      for contract parity only.
//   Rubber_Vehicle.hlsl: PS c0 surfProps is DECLARED BUT NEVER READ (grep:
//      no `surfProps.` member access) - the PS-side upload there is dead
//      weight kept for register parity. VehiclePBR_Modern retired c0 and
//      Glass_Vehicle no longer declares it, so their PS c0 uploads were
//      removed.
//
// .y (SPEC) SEMANTICS: the Env cb writes material->surfaceProps.specular
//   there — which for SA is the ENVMAP-FLAG BITFIELD (read back as
//   *(RwUInt32*)&material->surfaceProps.specular & 1/2/4 at :2010-2013), not
//   a magnitude — while setupMaterial and the leeds cb write 0.0. No bound
//   shader reads it, so both are inert. If a spec scale is ever wanted, use
//   PS c44.y (envSpecularityMult), the live knob — do NOT start reading c20.y.
//   (The Xbox c26 mirror of this slot is the one exception: main_xboxCar reads
//   it as a real spec scale, and SetupMaterial_Xbox writes the computed
//   `specularity` there — never the flag bitfield.)
// ===========================================================================

// ===========================================================================
// CROSS-PIPE REFLECTION MASTER SWITCHES
// ---------------------------------------------------------------------------
// The Modern/EnvPBR callback is the reference config surface. This file's
// legacy callbacks honor a Modern key only where the legacy shader/FFP path
// has the same concept; everything else stays PBR-only and is listed in the
// parity matrix below.
//
// ReflectionProfile (defined with its resolver further down) is the ONE place
// the env/reflection knobs are resolved. That block sits after the legacy
// callbacks in this file, so these accessors are forward-declared here and
// defined next to the resolver. Every legacy env-capable callback resolves the
// scalars ONCE per draw and applies them through vehScaleIfNot1(): a factor of
// exactly 1.0 (every shipped default) returns the input untouched, so the
// legacy uploads stay bit-identical at default config.
//
// PARITY MATRIX (key | Modern | legacy | verdict)
//   dualPassVehicle            | draw gate      | PS2/PC/Spec/Xbox/leeds/
//                              |                | mobile/Env/NEO same gate
//                              |                | -> SHARED
//   vehPrelightFallback        | VS c28.x       | PS2 IV branch only (the only
//                              |                | legacy path binding
//                              |                | main_vehiclePBR) -> SHARED
//                              |                | where the same VS is bound
//   vehEnvIntensity (refl)     | env coverage   | PS2/Spec/leeds/mobile/Xbox/
//                              |                | Env env-strength scalar
//                              |                | -> NOW HONORED (no-op at 1.0)
//   envShininessMult (refl)    | shininess      | PS2/Spec/leeds/mobile/Env
//                              |                | -> NOW HONORED (Xbox has no
//                              |                | shininess term)
//   envSpecularityMult (refl)  | PS c44.y       | PS2/Spec/mobile/Xbox/Env
//                              |                | -> NOW HONORED
//   envFresnel / envPower      | VS/PS shaping  | Env cb only: the PS2/Spec/
//                              |                | mobile shaders do not read
//                              |                | those fxParams slots
//   vehEnvStrengthMode (refl)  | PS c44.z       | PBR-only: legacy shaders have
//                              |                | no content-vs-coverage split
//   vehEnvFallback (refl)      | PS c20.y       | PBR-only: no env source chain
//                              |                | in the legacy shaders
//   vehEnvMask (refl)          | PS c20.w       | Env always applies
//                              |                | CarReflectionMask (s2); honoring
//                              |                | 0 needs a white fallback tex
//   vehWetEnv (refl)           | PS c20.z       | PBR-only: no wet term
//   vehEnvGlint (refl)         | PS c44.w       | PBR-only (Mobile's own sun
//                              |                | spec term is driven by
//                              |                | specularity, not this key)
//   chrome*/vehAutoChrome      | c22/c3/c44     | PBR classification only
//   iblAmbientWeight/skyReflect| c20.x / c28.w  | PBR/IBL only
//   vehPBRLayers               | PS c46.x       | PBR layer mask by definition
//   texAlphaClassify           | blend/atest    | NOT wired to legacy: default
//                              |                | is 1 and its verdicts would
//                              |                | change legacy output at default
//   leedsShininessMult         | -              | leeds-only tunable (kept)
//   vehiclePipe                | dispatch       | Switch + leeds VCS blend
//   treeFx / treeWind          | -              | not vehicle: TreeAlpha profile
//                              |                | is applied once in main.cpp
//   shadowContractEnable       | -              | not vehicle: consumer is
//                              |                | shadowContract.cpp
// CAR_PC (game callback at 0x5D9900) and CAR_NEO (CarPipe::RenderCallback in
// neoCarpipe.cpp) are legacy callbacks that live outside this file, so their
// internals are out of this lane's scope.
// ===========================================================================

void *vehiclePipeVS;
void *envCarVS, *envCarPS;
void *ps2CarFxVS;
void *specCarFxVS;
void *specCarFxPS;
void *vehiclePBRVS;
void *xboxCarVS;
void *leedsCarFxVS;
void *gtaivVehicleVS;
void *gtaivVehiclePS;
void *mobileVehiclePipeVS, *mobileVehiclePipePS;
void *ps2EnvSpecFxPS;	// also used by the building pipeline
int renderingWheel;
extern void pipeEnsureIBLBuffer(void);	// pipelinecommon.cpp — shared once-per-frame IBL gate
extern void pipeForceAlphaBlock(void);	// buildingPipe.cpp — layer-3 alpha/blend repair
                                        // (the alpha half of pipeForceCullMode)
extern RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);	// pipelinecommon.cpp — rw alpha-func -> D3DCMP

// ===========================================================================
// GTA IV vehicle draw instrumentation + SEH fence
// ---------------------------------------------------------------------------
// Crash cause pinned here: the [VehIV] receipt readback called
//   GetVertexShaderConstantF(19, vsC19, 2)
//   GetPixelShaderConstantF(19, psC19, 2)
// with vsC19/psC19 declared as float[4]. The count is in float4 REGISTERS
// (2 -> 32 bytes), so both calls wrote 16 bytes past the array -> stack
// corruption. On return the /GS cookie check fastfails (0xC0000409), which
// bypasses the VEH and the unhandled filter: exactly the silent vanish with
// no dump right after the [VehIV] line, on the first receipt that ran. The
// readback now uses 8-float buffers for the c19+c20 pair.
//
// Durable receipts (dbglog is write-through, so they survive a vanish):
//   [VehIVpre]   before D3D9RenderDual (meshIdx/dual/hdr/inst/vs/ps/numMeshes)
//   [VehIVdraw]  right after it returns
//   [VehIVfx]    FX-pass entry / preDraw / draw / postDraw
//   [VehIVfault] code addr where=<pre|draw|fx> - the SEH fence catches the
//                fault and the caller returns from the callback instead of
//                letting it propagate.
// First 8 IV draws always log these even with postfxDumpDebug=0; ivTrace
// extends the budget via vehIvReceiptWant. Every fenced helper is POD /
// volatile only (no C++ objects) so C2712 cannot fire.
// ===========================================================================
struct VehFxParams {
	float fxSwitch;
	float shininess;
	float specularity;
	float lightmult;
};

struct VehIvPreCtx {
	unsigned int idx;
	unsigned int frame;
	void *atomic;
	const char *tex;
	int dual;
	RxD3D9ResEntryHeader *hdr;
	RxD3D9InstanceData *inst;
	void *vs;
	void *ps;
	int want;
};

struct VehIvFxCtx {
	RpAtomic *atomic;
	RpMaterial *material;
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	VehicleRenderState *state;
	const VehReflLegacyScalars *reflScalars;
	VehFxParams *fxParams;
	unsigned int idx;
	int fxLog;
};

static unsigned int s_vehIvSpanNo = 0;	// bounded [VehIVpre/draw/fx] index
static volatile DWORD s_vehIvFaultCode = 0;
static void *volatile s_vehIvFaultAddr = NULL;

static void
vehIvCapture(EXCEPTION_POINTERS *ep)
{
	DWORD code = 0;
	void *addr = NULL;
	if(ep && ep->ExceptionRecord){
		code = ep->ExceptionRecord->ExceptionCode;
		addr = ep->ExceptionRecord->ExceptionAddress;
		if(code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2)
			addr = (void*)ep->ExceptionRecord->ExceptionInformation[1];
	}
	s_vehIvFaultCode = code;
	s_vehIvFaultAddr = addr;
}

static void
vehIvLogFault(DWORD code, void *addr, const char *where)
{
	dbglog("[VehIVfault] code=0x%08X addr=%p where=%s",
	       (unsigned)code, addr, where ? where : "?");
}

#define VEH_IV_SEH_FILTER() \
	(vehIvCapture(GetExceptionInformation()), EXCEPTION_EXECUTE_HANDLER)

// Pre stage: emits [VehIVpre] and validates the header fields before the draw.
static int
vehIvFencePre(VehIvPreCtx *c)
{
	volatile DWORD code = 0;
	__try {
		if(c->want){
			int nm = c->hdr ? (int)c->hdr->numMeshes : -1;
			dbglog("[VehIVpre] n=%u frame=%u atomic=%p tex='%s' dual=%d "
			       "resEntryHeader=%p instancedData=%p vs=%p ps=%p numMeshes=%d",
			       c->idx, c->frame, c->atomic, c->tex ? c->tex : "", c->dual,
			       (void*)c->hdr, (void*)c->inst, c->vs, c->ps, nm);
		}
	} __except(VEH_IV_SEH_FILTER()) {
		code = s_vehIvFaultCode;
	}
	if(code){
		vehIvLogFault(code, s_vehIvFaultAddr, "pre");
		return 0;
	}
	return 1;
}

// Draw stage: D3D9RenderDual + [VehIVdraw] right after it returns.
static int
vehIvFenceDraw(int dual, RxD3D9ResEntryHeader *hdr, RxD3D9InstanceData *inst,
               int runDraw, unsigned int idx, unsigned int frame, void *atomic,
               const char *tex, int wantDraw)
{
	volatile DWORD code = 0;
	volatile int ran = 0;
	__try {
		if(runDraw){
			D3D9RenderDual(dual, hdr, inst);
			ran = 1;
		}
		if(wantDraw)
			dbglog("[VehIVdraw] n=%u frame=%u atomic=%p tex='%s' draw=%d returned=1",
			       idx, frame, atomic, tex ? tex : "", (int)ran);
	} __except(VEH_IV_SEH_FILTER()) {
		code = s_vehIvFaultCode;
	}
	if(code){
		vehIvLogFault(code, s_vehIvFaultAddr, "draw");
		return 0;
	}
	return 1;
}

// FX pass body (PS2 callback): moved out of the callback verbatim so the IV
// branch can fence it with a no-unwind helper. POD-only locals.
static void
vehPs2FxPass(VehIvFxCtx *c)
{
	RpAtomic *atomic = c->atomic;
	RpMaterial *material = c->material;
	RxD3D9ResEntryHeader *resEntryHeader = c->resEntryHeader;
	RxD3D9InstanceData *instancedData = c->instancedData;
	VehicleRenderState *state = c->state;
	const VehReflLegacyScalars *refl = c->reflScalars;
	VehFxParams *fxParams = c->fxParams;
	CustomEnvMapPipeMaterialData *envData;
	CustomEnvMapPipeAtomicData *atmEnvData;
	CustomSpecMapPipeMaterialData *specData;
	RwUInt32 materialFlags;
	RwBool hasEnv1, hasEnv2, hasSpec;
	RwMatrix envmat;
	RwV4d envXform = { 0.0f, 0.0f, 0.0f, 0.0f };
	int fxpass = 0;

	if(!material || !state || !fxParams)
		return;

	materialFlags = *(RwUInt32*)&material->surfaceProps.specular;
	hasEnv1  = !!(materialFlags & 1);
	hasEnv2  = !!(materialFlags & 2);
	hasSpec  = !!(materialFlags & 4) && !renderingWheel;
if(betaEnvmaptest) hasSpec = false;
	if(c->fxLog)
		dbglog("[VehIVfx] n=%u stage=entry flags=0x%08X env1=%d env2=%d spec=%d",
		       c->idx, (unsigned)materialFlags, hasEnv1 ? 1 : 0, hasEnv2 ? 1 : 0, hasSpec ? 1 : 0);
	// Needed: materialFlags bits can be set even when the matFX effect is not
	// envmap (bump/other effects); without this guard envData below would be invalid.
	if(RpMatFXMaterialGetEffects(material) != rpMATFXEFFECTENVMAP){
		hasEnv1 = false;
		hasEnv2 = false;
		hasSpec = false;
	}

	fxParams->shininess = 0.0f;
	fxParams->specularity = 0.0f;
	// Plugin slot guard: a non-positive offset would point outside the
	// material (same check normalmap.cpp runs before the same macro).
	envData = (CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0)
		? *GETENVMAP(material) : NULL;
	specData = (CCustomCarEnvMapPipeline__ms_specularMapPluginOffset > 0)
		? *GETSPECMAP(material) : NULL;
	// The MatFX plugin slots can read NULL even when the flag bit is set
	// (defaultFuncs' PC cb checks the pointer the same way); drop the
	// branch instead of dereferencing a NULL plugin datum.
	if(!envData){
		hasEnv1 = false;
		hasEnv2 = false;
	}
	if(!specData)
		hasSpec = false;
	if(hasEnv1){
		fxParams->fxSwitch = 1;
		fxParams->shininess = envData->GetShininess();
		CCustomCarEnvMapPipeline__SetupEnv(atomic, carfx_env1Frame, &carfx_env1Inv, &envmat);
		RwD3D9SetVertexShaderConstant(REG_envmat, &envmat, 3);
		RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);	// is this needed?
		RwD3D9SetTexture(envData->texture, 1);
		CCustomCarEnvMapPipeline__Env1Xform(&envmat, envData, &envXform.x);
		envXform.z = envData->GetScaleX();
		envXform.w = envData->GetScaleY();
if(betaEnvmaptest){
	envXform.z *= envmap2tweak;
	envXform.w *= envmap2tweak;
}
		fxpass = 1;
	}else if(hasEnv2){
		fxParams->fxSwitch = 2;
		fxParams->shininess = envData->GetShininess();
		CCustomCarEnvMapPipeline__SetupEnv(atomic, carfx_env2Frame, &carfx_env2Inv, &envmat);
		RwD3D9SetVertexShaderConstant(REG_envmat, &envmat, 3);
		RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);	// is this needed?
		RwD3D9SetTexture(envData->texture, 1);
		atmEnvData = CCustomCarEnvMapPipeline__AllocEnvMapPipeAtomicData(atomic);
		if(!atmEnvData){
			dbglog("PS2_CB: atmEnvData NULL (pool full), skipping env2 for atomic %p", atomic);
			// fxAdditiveBlend (the only TEXTUREADDRESS restore on the
			// success path) is skipped here; hand back the cb-entry
			// addressing before leaving.
			vehiclePipe_restoreTextureAddress(state);
			return;
		}
		CCustomCarEnvMapPipeline__Env2Xform(atomic, &envmat, envData, atmEnvData, &envXform.x);
		envXform.z = envData->GetScaleX();
		envXform.w = envData->GetScaleY();
		fxpass = 1;
	}

	// Same env master knobs as the Modern/Env paths: envIntensity is the
	// overall reflection strength, envShininessMult shapes the env term.
	// vehScaleIfNot1 keeps the default (1.0) upload bit-identical.
	if(hasEnv1 || hasEnv2){
		fxParams->shininess = vehScaleIfNot1(fxParams->shininess, refl->envIntensity);
		fxParams->shininess = vehScaleIfNot1(fxParams->shininess, refl->envShininessMult);
	}

	if(hasSpec){
		fxParams->specularity = vehScaleIfNot1(specData->specularity, refl->envSpecularityMult);
		RwD3D9SetTexture(specData->texture, 2);
		fxpass = 1;
	}

	// main_ps2CarFx computes envNormal = mul(envmat, N) unconditionally
	// and both env branches read envXform; on the spec-only path neither
	// env branch ran, so c31 (uploaded at the fx pass below) and c32-c34
	// held stack garbage / the previous draw's values. Upload a defined
	// neutral: identity envmat, zero envXform (same fix as the spec cb).
	if(hasSpec && !hasEnv1 && !hasEnv2){
		static const float envmatIdentity[12] = {
			1.0f, 0.0f, 0.0f,
			0.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 1.0f };
		RwD3D9SetVertexShaderConstant(REG_envmat, envmatIdentity, 3);
		envXform.x = envXform.y = envXform.z = envXform.w = 0.0f;
	}
	// Finite guards on the values this pass uploads to VS c30/c31/c32:
	// material env data is game memory and can carry NaN/Inf, which would
	// poison the env UVs and read black in SM3.0. Valid values unchanged.
	fxParams->shininess = vehFiniteOr0(fxParams->shininess);
	fxParams->specularity = vehFiniteOr0(fxParams->specularity);
	envXform.x = vehFiniteOr0(envXform.x);
	envXform.y = vehFiniteOr0(envXform.y);
	envXform.z = vehFiniteOr0(envXform.z);
	envXform.w = vehFiniteOr0(envXform.w);

	if(c->fxLog)
		dbglog("[VehIVfx] n=%u stage=preDraw fxpass=%d fxSwitch=%.0f shin=%.3f spec=%.3f envData=%p specData=%p",
		       c->idx, fxpass, fxParams->fxSwitch, fxParams->shininess,
		       fxParams->specularity, (void*)envData, (void*)specData);

	if(fxpass){
		if(vehBindVS(ps2CarFxVS, "ps2carfx_vs")){
			// ps2EnvSpecFxPS samples envMapTex(s1) * envcolor + maskTex(s2) *
			// speccolor — the binds above already put env on s1 and the spec
			// map on s2 (backup_original/vehiclePipe.cpp:524 did the same).
			// simplePS would sample s0 (diffuse) at env UVs instead — the
			// wrong-texture bug. NULL-guard: if the resource failed to load,
			// keep today's stable behaviour rather than binding a NULL PS.
			void *ivFxPs = vehBindPS(ps2EnvSpecFxPS, "ps2carfx_ps");

			RwD3D9SetVertexShaderConstant(REG_fxParams, fxParams, 1);
			RwD3D9SetVertexShaderConstant(REG_envXform, &envXform, 1);

			if(c->fxLog)
				dbglog("[VehIVfx] n=%u stage=draw vs=%p ps=%p",
				       c->idx, ps2CarFxVS, ivFxPs);
			vehiclePipe_fxAdditiveBlend(resEntryHeader, instancedData, state);
			if(c->fxLog)
				dbglog("[VehIVfx] n=%u stage=postDraw", c->idx);
		}else
			vehiclePipe_restoreTextureAddress(state);
	}
}

static int
vehIvFenceFx(VehIvFxCtx *c)
{
	volatile DWORD code = 0;
	__try {
		vehPs2FxPass(c);
	} __except(VEH_IV_SEH_FILTER()) {
		code = s_vehIvFaultCode;
	}
	if(code){
		vehIvLogFault(code, s_vehIvFaultAddr, "fx");
		return 0;
	}
	return 1;
}

void
CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpAtomic *atomic;
	RwInt32	numMeshes;
	RwBool noFx;
	RpMaterial *material;
	RwBool hasAlpha;
	VehFxParams fxParams = {};
	RwMatrix specmat;
	RwV3d specdir;
	RwMatrix lightmat;
	float transform[16];
	memset(&fxParams, 0, sizeof(fxParams));

	atomic = (RpAtomic*)object;
	// Null guard: this callback is also reached directly as the NEO/MODERN/
	// MOBILE/GTAIV fallback and reads repEntry/config/atomic unconditionally.
	if(!repEntry || !atomic || !config)
		return;

	// Bounded receipt tracing (see the block above the callback). Off means
	// every added branch below is a single predictable load.
	const bool ivTrace = config && config->postfxDumpDebug;
	LONGLONG ivCbQpc0 = 0;
	if(ivTrace){
		LARGE_INTEGER q;
		QueryPerformanceCounter(&q);
		ivCbQpc0 = q.QuadPart;
	}

	_rwD3D9EnableClippingIfNeeded(object, type);

	float colorscale = 1.0f;
	RwD3D9SetPixelShaderConstant(0, &colorscale, 1);

	pipeGetComposedTransformMatrix(atomic, transform);
	vehSanitizeMatrix16(transform);
	RwD3D9SetVertexShaderConstant(REG_transform, transform, 4);

	RwFrame *atomicFrame_ps2 = RpAtomicGetFrame(atomic);
	if(!atomicFrame_ps2){
		RwD3D9SetVertexShader(NULL);
		RwD3D9SetPixelShader(NULL);
		if(ivTrace) vehIvFrameTail(atomic, ivCbQpc0);
		return;
	}
	if(flags & rpGEOMETRYLIGHT){
		RwMatrix *ps2LTM = RwFrameGetLTM(atomicFrame_ps2);
		if(!ps2LTM || RwMatrixInvert(&lightmat, ps2LTM) == NULL){
			RwMatrixSetIdentity(&lightmat);
			if(dbglog_throttle("inv_lightmat_ps2"))
				dbglog("[VEHICLE] PS2: %s -> identity light matrix",
					ps2LTM ? "singular atomic LTM" : "atomic LTM NULL");
		}
		uploadLights(&lightmat);
	}else
		uploadNoLights();

	vehiclePipe_setupResEntry(repEntry, &resEntryHeader, &instancedData, &numMeshes);

	VehicleRenderState state;
	vehiclePipe_saveRenderState(&state);

	noFx = CVisibilityPlugins__GetAtomicId(atomic) & 0x6000;
	fxParams.lightmult = CCustomCarEnvMapPipeline__m_EnvMapLightingMult;
	// Cross-pipe reflection master switches (matrix at the top of the file).
	// Resolved once per draw; every factor is exactly 1.0 at shipped defaults.
	const VehReflLegacyScalars reflScalars = vehResolveLegacyReflScalars();
	CCustomCarEnvMapPipeline__SetupSpec(atomic, &specmat, &specdir);
	RwD3D9SetVertexShaderConstant(REG_specmat, &specmat, 3);
	RwD3D9SetVertexShaderConstant(REG_lightdir, &specdir, 1);

	// VS c28.x = vehPrelightFallback: the IV branch below binds vehiclePBRVS
	// (main_vehiclePBR), which reads c28 for the non-prelit lit-colour floor.
	// Only EnvPBR ever wrote it, so IV cars inherited whatever the previous
	// pass left there. Same register/value as EnvPBR, uploaded once per
	// callback before the mesh loop.
	// IV vehicle pipe: ordinary preset selector (vehiclePipe == CAR_GTAIV).
	if(config && config->vehiclePipe == CAR_GTAIV){
		// IV shade-side floor: a 0 fallback disables the only lift the
		// non-prelit main_vehiclePBR path has (c28 max() floor), leaving
		// body paint near-black on the shade side. Clamp the EFFECTIVE
		// upload at the use site so config/preset semantics stay as-is.
		const float prelightFloor = 0.15f;
		float prelightEff = vehFiniteOr0(config->vehPrelightFallback);
		if(prelightEff < prelightFloor)
			prelightEff = prelightFloor;
		float litFallback[4] = { prelightEff, 0.0f, 0.0f, 0.0f };
		RwD3D9SetVertexShaderConstant(28, litFallback, 1);
		if(dbglog_throttle("VehPrelight"))
			dbglog("[VehPrelight] fallback=%.2f floor=%.2f", prelightEff, prelightFloor);
	}

	for(; numMeshes--; instancedData++){
		if(!vehiclePipe_setupMaterial(instancedData, flags, &material, &hasAlpha))
			continue;

		// Receipt state for THIS mesh: ivMeshIdx is the bounded draw index
		// (shared by [VehIV] and [VehIVpost] so the pair can be matched),
		// matIn/matOut are the material colour before/after the IV halving.
		unsigned int ivMeshIdx = 0;
		RwRGBAReal ivMatInR = { 0.0f, 0.0f, 0.0f, 0.0f };
		RwRGBAReal ivMatOutR = { 0.0f, 0.0f, 0.0f, 0.0f };
		// GTA IV vehicles: ordinary preset selector (vehiclePipe == CAR_GTAIV).
		const bool ivPath = config && config->vehiclePipe == CAR_GTAIV;
		// [VehIVpre/draw/fx] bounded span index: first 8 IV draws per process
		// always log even with postfxDumpDebug=0, ivTrace extends the budget.
		unsigned int ivSpanIdx = 0;
		bool ivSpanLog = false;
		void *ivBoundVs = NULL;
		void *ivBoundPs = NULL;
		if(ivPath){
			// IV body path: ensure frame ambient/directional light is uploaded.
			// Meshes without rpGEOMETRYLIGHT took uploadNoLights() above, leaving
			// c4 at zero, so main_vehiclePBR's ambient term vanished and the
			// body landed on the prelight floor * 0.5 matCol (near black).
			if(!(flags & rpGEOMETRYLIGHT)){
				RwMatrix ivLightMat;
				RwMatrixSetIdentity(&ivLightMat);
				uploadLights(&ivLightMat);
			}
			ivSpanIdx = s_vehIvSpanNo++;
			ivSpanLog = (ivSpanIdx < 8u) || (ivTrace && vehIvReceiptWant(ivSpanIdx));

			// Defence-in-depth: setupMaterial()'s CopTrim heuristic uploads dimmed
			// surfProps (ambient/diffuse * 0.1) for near-white non-marker trim to
			// avoid PBR env/IBL cyan patches. EnvPBR overwrites surfProps later, but
			// the IV path (and PS2/simple fallbacks) do not - leaving copcarla/taxi
			// trim/panels near-black. Restore real material surfProps for IV draws.
			{
				float ivSurf[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
				ivSurf[0] = vehFiniteOr0(material->surfaceProps.ambient);
				ivSurf[2] = vehFiniteOr0(material->surfaceProps.diffuse);
				ivSurf[3] = (flags & rpGEOMETRYPRELIT) ? 1.0f : 0.0f;
				// Domain guard: keep surfProps finite and in sane range (no static dep).
				for(int _i = 0; _i < 4; _i++){
					if(!(ivSurf[_i] >= 0.0f)) ivSurf[_i] = 0.0f;
					if(ivSurf[_i] > 1.0f) ivSurf[_i] = 1.0f;
				}
				RwD3D9SetVertexShaderConstant(REG_surfProps, ivSurf, 1);
				// Bounded receipt (LOGGING ONLY - the restore above and the
				// c-surfProps upload are unchanged): the old check was
				// dbglog_throttle || renderFrame changed, and renderFrame
				// changes every frame, so the receipt was effectively per
				// draw (~100 lines/s, 40,050 lines in one run). Gate: first 8
				// per process always, then a change of the logged tuple
				// (tex/amb/diff/prelit) at most once per ~30 s (1800 frames
				// @60 fps), else a ~60 s (3600 frames) summary line. POD
				// statics with constant initializers: no dynamic init.
				enum { IVSURF_FIRST = 8, IVSURF_CHG_GAP = 1800, IVSURF_SUM_GAP = 3600 };
				static unsigned int s_ivSurfRestoreLastFrame = 0xFFFFFFFFu;
				static unsigned int s_ivSurfRestoreDraws = 0;
				static unsigned int s_ivSurfRestoreLogged = 0;
				static unsigned int s_ivSurfRestoreChanges = 0;
				static float s_ivSurfRestoreLastAmb = -1.0f;
				static float s_ivSurfRestoreLastDiff = -1.0f;
				static int s_ivSurfRestoreLastPrelit = -1;
				static char s_ivSurfRestoreLastTex[64] = { 0 };
				const unsigned int ivFrameNow = (unsigned int)RWSRCGLOBAL(renderFrame);
				const int ivPrelitNow = (flags & rpGEOMETRYPRELIT) ? 1 : 0;
				const char *ivTexNow = (material->texture && material->texture->name)
					? material->texture->name : "";
				s_ivSurfRestoreDraws++;
				const bool ivSurfChanged = (strncmp(ivTexNow, s_ivSurfRestoreLastTex,
					sizeof(s_ivSurfRestoreLastTex) - 1) != 0
					|| ivSurf[0] != s_ivSurfRestoreLastAmb
					|| ivSurf[2] != s_ivSurfRestoreLastDiff
					|| ivPrelitNow != s_ivSurfRestoreLastPrelit);
				if(ivSurfChanged)
					s_ivSurfRestoreChanges++;
				const bool ivSurfFirst = s_ivSurfRestoreLogged < (unsigned int)IVSURF_FIRST;
				const unsigned int ivSurfGap = ivFrameNow - s_ivSurfRestoreLastFrame;
				const bool ivSurfEmitChange = ivSurfChanged && ivSurfGap >= (unsigned int)IVSURF_CHG_GAP;
				const bool ivSurfEmitSum = ivSurfGap >= (unsigned int)IVSURF_SUM_GAP;
				if(ivSurfFirst || ivSurfEmitChange || ivSurfEmitSum){
					if(!ivSurfFirst && ivSurfEmitSum && !ivSurfEmitChange){
						dbglog("[IVSurfRestoreSum] frame=%u n=%u changed=%u logged=%u tex='%s' amb=%.3f diff=%.3f prelit=%d",
						       ivFrameNow, s_ivSurfRestoreDraws, s_ivSurfRestoreChanges,
						       s_ivSurfRestoreLogged, ivTexNow, ivSurf[0], ivSurf[2], ivPrelitNow);
					}else{
						dbglog("[IVSurfRestore] frame=%u tex='%s' amb=%.3f diff=%.3f prelit=%d",
						       ivFrameNow, ivTexNow, ivSurf[0], ivSurf[2], ivPrelitNow);
					}
					s_ivSurfRestoreLastFrame = ivFrameNow;
					s_ivSurfRestoreLastAmb = ivSurf[0];
					s_ivSurfRestoreLastDiff = ivSurf[2];
					s_ivSurfRestoreLastPrelit = ivPrelitNow;
					// Bounded owned copy: the source is game texture memory;
					// never keep a pointer that could dangle between frames.
					strncpy(s_ivSurfRestoreLastTex, ivTexNow, sizeof(s_ivSurfRestoreLastTex) - 1);
					s_ivSurfRestoreLastTex[sizeof(s_ivSurfRestoreLastTex) - 1] = '\0';
					s_ivSurfRestoreLogged++;
				}
			}
		}
		//
		// Root cause of the broken IV look (verified by disassembling the
		// frozen resources/cso/GTAIVVehicle_vs.cso / GTAIVVehicle_ps.cso):
		//   - the frozen IV VS declares NO texcoord input; it derives UVs
		//     from the normal (c31/c32) -> diffuse smears across the body;
		//   - the frozen IV PS reads NO constants:
		//       out = v2.w*(env*v2 - d) + 2*d   (RGB doubled), alpha = d.a;
		//   - its sources were deleted in commit d2faefa (PS still carries
		//     a merge conflict) and tools/fast_build.py skips GTAIV VS
		//     entries, so the CSO cannot be rebuilt here.
		// Contract re-verified from that bytecode (D3DDisassemble):
		//   IV PS in : dcl_texcoord v0.xy, dcl_color v1, dcl_color1 v2,
		//              dcl_2d s0, dcl_2d s1 - no constant reads at all;
		//              out = 2*(s0*v1) + v2.w*((s1*v2) - s0*v1),
		//              alpha = (s0*v1).w (only RGB is doubled).
		//   IV VS in : dcl_position v0, dcl_normal v1, dcl_color v2
		//              (no texcoord); out o1.xy = TEXCOORD0 (env UV),
		//              o4 = COLOR0 (lit*matCol), o5 = COLOR1
		//              (fresnel*fxParams.x); constants c30 fxParams,
		//              c31 envXform, c32-c34 envmat, c35 eye.
		//   PBR VS out: TEXCOORD0 real UV, COLOR0 saturate(lit)*matCol,
		//              COLOR1 lerp(1,b^5,c21.x)*c21.w; c21 fxParams,
		//              c30-c33 world, c34 eye.
		// The IV PS's input layout is a strict subset of both VS outputs,
		// so both pairs are layout-coherent; the PBR VS is chosen because
		// it is the only one that supplies a real TEXCOORD0 (the IV VS
		// has no texcoord input), which is why the IV VS is legacy-only.
		// Instead of the smeared frozen VS we pair gtaivVehiclePS with the
		// existing vehiclePBRVS (entry main_vehiclePBR, shaders/vehiclePipeVS.hlsl):
		//   PS v0 (texcoord bank) <- TEXCOORD0 = real UV
		//   PS v1 (color bank)    <- COLOR0    = saturate(lit)*matCol
		//                                 (same formula as the frozen IV VS)
		//   PS v2 (color1 bank)   <- COLOR1    = lerp(1,b^5,fresnel)*shininess
		// c21 (fxParams of that entry) = 0 forces COLOR1 to an exact 0 ->
		// the PS env term (v2.w * ...) collapses and stale s1 cannot wash
		// the mesh white; the surviving output is 2*diff*lit*matCol, so
		// matCol RGB is halved below (alpha untouched) to land on the
		// intended 1x brightness. IV's real-time env reflections keep
		// coming from the PS2-callback MatFX env FX pass below
		// (hasEnv1/hasEnv2 -> ps2CarFxVS + envData->texture) — unchanged.
		bool mainVsOk = true;
		if(ivPath){
			if(ivTrace) ivMeshIdx = s_vehIvDrawNo++;
			if(!gtaivVehiclePS){
				// IV PS handle missing: never bind NULL and never inherit a
				// stale PS. PS2 pair instead, one [IVFallback] line per pipe;
				// if that pair is missing too, mainVsOk = false skips the draw.
				if(dbglog_first("ivveh_missing"))
					dbglog("[IVFallback] %s missing - using PS2 pair (VS=%p PS=%p)",
					       "gtaivVehiclePS", gtaivVehicleVS, gtaivVehiclePS);
				mainVsOk = vehBindVS(vehiclePipeVS, "ivfallback_vs");
				void *fbPs = vehBindPS(simplePS, "ivfallback_ps");
				ivBoundVs = vehiclePipeVS;
				ivBoundPs = simplePS;
				mainVsOk = mainVsOk && fbPs;
				if(!mainVsOk && dbglog_first("ivveh_nopair"))
					dbglog("[IVFallback] %s also missing - draw skipped (VS=%p PS=%p)",
					       "PS2 pair", vehiclePipeVS, simplePS);
			}else if(vehiclePBRVS){
				RwD3D9SetVertexShader(vehiclePBRVS);
				vehBindPS(gtaivVehiclePS, "iv_vehicle_ps");
				ivBoundVs = vehiclePBRVS;
				ivBoundPs = gtaivVehiclePS;
				// c21 = fxParams {fresnel, -, -, shininess} -> COLOR1 = 0
				static const float ivFxZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
				RwD3D9SetVertexShaderConstant(21, ivFxZero, 1);
				// world (c30-c33) + eye (c34) for main_vehiclePBR's guarded
				// world-space outputs (only TEXCOORD1-4, which the IV PS
				// does not read) — keep them finite/deterministic. Same
				// upload pattern as the Env cb at vehiclePipe.cpp:1542-1556;
				// pipeWorldMat was set by pipeGetComposedTransformMatrix
				// above (:635) and is still the one for THIS atomic. The FX
				// pass below stomps c30/c31/c32, but the next mesh's branch
				// re-establishes them before its own draw.
				float ivWorld[16];
				pipeGetWorldMatrix(ivWorld);
				vehSanitizeMatrix16(ivWorld);
				RwD3D9SetVertexShaderConstant(30, ivWorld, 4);
				RwV3d ivEye = { 0.0f, 0.0f, 0.0f };
				RwCamera *ivCam = (RwCamera*)RWSRCGLOBAL(curCamera);
				if(ivCam){
					RwFrame *ivCamFrame = RwCameraGetFrame(ivCam);
					if(ivCamFrame){
						RwMatrix *ivCamLTM = RwFrameGetLTM(ivCamFrame);
						if(ivCamLTM) ivEye = ivCamLTM->pos;
					}
				}
				ivEye.x = vehFiniteOr0(ivEye.x);
				ivEye.y = vehFiniteOr0(ivEye.y);
				ivEye.z = vehFiniteOr0(ivEye.z);
				RwD3D9SetVertexShaderConstant(34, &ivEye, 1);
				// Compensate the frozen IV PS's RGB doubling (see above).
				// Overrides the pipeUploadMatCol() write from
				// vehiclePipe_setupMaterial() (:591) — same register, same
				// pass, deterministic order: this is the final value the
				// draw sees.
				//
				// NOT GTA IV parity: IV's paint PS multiplies the albedo by
				// matDiffuseColor exactly once (gta_vehicle_paint1PS2.asm:177
				// `mul r0.xyz, r0, c66`) and never halves it. The 0.5 below is
				// a compensation of OUR PS pairing: the frozen IV PS doubles
				// RGB (`add r1.xyz, r1, r1`, GTAIVVehicle_ps.cso), so
				// out = 2*d + v2.w*(env*v2 - d) and the halving is exact iff
				// COLOR1 (v2) is 0 - which the c21 = 0 upload above guarantees.
				RwRGBAReal ivMatCol;
				RwRGBA ivColor = vehEffectiveMatColor(material);
				if(flags & rpGEOMETRYMODULATEMATERIALCOLOR)
					RwRGBARealFromRwRGBA(&ivMatCol, &ivColor);
				else{
					ivMatCol.red = 1.0f; ivMatCol.green = 1.0f;
					ivMatCol.blue = 1.0f; ivMatCol.alpha = 1.0f;
				}
				RwRGBAReal ivMatIn = ivMatCol;	// receipt: before the 0.5
				ivMatCol.red *= 0.5f;
				ivMatCol.green *= 0.5f;
				ivMatCol.blue *= 0.5f;
				RwD3D9SetVertexShaderConstant(REG_matCol, &ivMatCol, 1);
				// PS constants kept for a future rebuilt IV PS: the frozen IV PS
				// reads NO constants (both uploads are inert today) — c0 gets the
				// fxParams struct as-is (NOT zeros), c1 colorScale = {1,0,0,0}.
				float psParams[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
				RwD3D9SetPixelShaderConstant(0, &fxParams, 1);
				RwD3D9SetPixelShaderConstant(1, psParams, 1);
				// [VehIV] receipt: one line per IV draw, after every constant
				// of this branch is final. Bounded by index (first 60 draws,
				// then every 60th) when postfxDumpDebug is on - otherwise the
				// old 2 s throttle. n= is the draw index shared with
				// [VehIVpost], so a pre line without its post line is a draw
				// that never returned. The draw's RGB is a product of three
				// factors - out = tex * lit * matCol - so a body that lands on
				// the grade floor ((2,2,2), poolbatch-P9 D1) can only come from
				// one of them. The readback shows the exact c4/c5/c19/c20/c21/
				// c28 the VS consumes plus the PS bank values that nothing on
				// this path re-uploads, which separates "no lights",
				// "surfAmb ~ 0" and "paint colour ~ 0" in one run.
				// matIn is the material colour, matOut the halved value bound.
				if(ivTrace ? vehIvReceiptWant(ivMeshIdx) : dbglog_throttle("VehIV")){
					const char *ivTexName = (material->texture && material->texture->name)
						? material->texture->name : "";
					RwUInt32 ivSpecBits = *(RwUInt32*)&material->surfaceProps.specular;
					bool ivMatFxEnv = RpMatFXMaterialGetEffects(material) == rpMATFXEFFECTENVMAP;
					// Readback: a failed Get leaves the zeros, the ok flags say so.
					// c19+c20 are read as 2 float4 REGISTERS -> 8 floats each
					// (the old float[4] buffers overflowed the stack by 16
					// bytes per call and fastfailed on the /GS cookie check).
					float vsC4[4] = {0,0,0,0}, vsC5[4] = {0,0,0,0};
					float vsC19[8] = {0,0,0,0,0,0,0,0};
					float vsC21[4] = {0,0,0,0}, vsC28[4] = {0,0,0,0};
					float psC19[8] = {0,0,0,0,0,0,0,0};
					float psC22[8] = {0,0,0,0,0,0,0,0};
					bool vsOk = d3d9device &&
						SUCCEEDED(d3d9device->GetVertexShaderConstantF(4, vsC4, 1)) &&
						SUCCEEDED(d3d9device->GetVertexShaderConstantF(5, vsC5, 1)) &&
						SUCCEEDED(d3d9device->GetVertexShaderConstantF(19, vsC19, 2)) &&
						SUCCEEDED(d3d9device->GetVertexShaderConstantF(21, vsC21, 1)) &&
						SUCCEEDED(d3d9device->GetVertexShaderConstantF(28, vsC28, 1));
					bool psOk = d3d9device &&
						SUCCEEDED(d3d9device->GetPixelShaderConstantF(19, psC19, 2)) &&
						SUCCEEDED(d3d9device->GetPixelShaderConstantF(22, psC22, 2));
					// v2 = lerp(1, b^5, c21.x) * c21.w: the PS env term is
					// exactly 0 iff c21 is.
					bool ivEnvTermOff = vsOk
						? (vsC21[0] == 0.0f && vsC21[1] == 0.0f && vsC21[2] == 0.0f && vsC21[3] == 0.0f)
						: true;
					// Hand the pair to [VehIVpost] (same mesh, after the draw).
					ivMatInR = ivMatIn;
					ivMatOutR = ivMatCol;
					// [VehIVstate]: the raw device state bound at this draw.
					// If the draw never returns, this is the state it died with.
					// Get* addrefs, so release after logging (the device keeps
					// its own reference while the object is bound).
					if(ivTrace && d3d9device){
						IDirect3DVertexShader9 *ivVsBound = NULL;
						IDirect3DPixelShader9 *ivPsBound = NULL;
						IDirect3DBaseTexture9 *ivTexBound[4] = { NULL, NULL, NULL, NULL };
						DWORD ivBlend = 0, ivSrc = 0, ivDst = 0;
						DWORD ivZ = 0, ivZw = 0, ivCo = 0, ivAo = 0;
						// SEH-fenced receipt: GetVertexShader/GetPixelShader/
						// GetTexture AddRef their results. A driver fault in a
						// later query or in dbglog must not strand those
						// references — the __finally releases every acquired
						// pointer on the normal path and on unwind alike.
						__try {
							HRESULT ivHr = d3d9device->GetVertexShader(&ivVsBound);
							ivHr |= d3d9device->GetPixelShader(&ivPsBound);
							for(int ivS = 0; ivS < 4; ivS++)
								ivHr |= d3d9device->GetTexture(ivS, &ivTexBound[ivS]);
							ivHr |= d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &ivBlend);
							ivHr |= d3d9device->GetRenderState(D3DRS_SRCBLEND, &ivSrc);
							ivHr |= d3d9device->GetRenderState(D3DRS_DESTBLEND, &ivDst);
							ivHr |= d3d9device->GetRenderState(D3DRS_ZENABLE, &ivZ);
							ivHr |= d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &ivZw);
							ivHr |= d3d9device->GetTextureStageState(0, D3DTSS_COLOROP, &ivCo);
							ivHr |= d3d9device->GetTextureStageState(0, D3DTSS_ALPHAOP, &ivAo);
							dbglog("[VehIVstate] n=%u atomic=%p %s vs=%p ps=%p "
							       "s0=%p s1=%p s2=%p s3=%p "
							       "blend=%lu src=%lu dst=%lu z=%lu zw=%lu t0op=(%lu,%lu)",
							       ivMeshIdx, atomic, SUCCEEDED(ivHr) ? "ok" : "FAIL",
							       (void*)ivVsBound, (void*)ivPsBound,
							       (void*)ivTexBound[0], (void*)ivTexBound[1],
							       (void*)ivTexBound[2], (void*)ivTexBound[3],
							       (unsigned long)ivBlend, (unsigned long)ivSrc,
							       (unsigned long)ivDst, (unsigned long)ivZ,
							       (unsigned long)ivZw, (unsigned long)ivCo,
							       (unsigned long)ivAo);
						} __finally {
							if(ivVsBound) ivVsBound->Release();
							if(ivPsBound) ivPsBound->Release();
							for(int ivS = 0; ivS < 4; ivS++)
								if(ivTexBound[ivS]) ivTexBound[ivS]->Release();
						}
					}
					dbglog("[VehIV] n=%u frame=%u tex='%s' texWhite=%d prelit=%d "
					       "matIn=(%.3f,%.3f,%.3f,%.3f) matOut=(%.3f,%.3f,%.3f) "
					       "surfA=%.3f surfD=%.3f envPS=%s fxEnv=%d%d spec=%d | "
					       "vs%s amb=(%.3f,%.3f,%.3f) dir0=(%.3f,%.3f,%.3f) "
					       "c19=(%.3f,%.3f,%.3f) c20=(%.3f,%.3f,%.3f,%.3f) "
					       "c21=(%.3f,%.3f,%.3f,%.3f) c28=%.3f | "
					       "ps%s c19=(%.3f,%.3f,%.3f,%.3f) c20=(%.3f,%.3f,%.3f,%.3f) "
					       "c22=(%.3f,%.3f,%.3f,%.3f) c23=(%.3f,%.3f,%.3f,%.3f)",
					       ivMeshIdx, RWSRCGLOBAL(renderFrame), ivTexName,
					       vehMaterialTexMissing(material) ? 1 : 0,
					       (flags & rpGEOMETRYPRELIT) ? 1 : 0,
					       ivMatIn.red, ivMatIn.green, ivMatIn.blue, ivMatIn.alpha,
					       ivMatCol.red, ivMatCol.green, ivMatCol.blue,
					       material->surfaceProps.ambient, material->surfaceProps.diffuse,
					       ivEnvTermOff ? "off" : "on",
					       (ivMatFxEnv && (ivSpecBits & 1)) ? 1 : 0,
					       (ivMatFxEnv && (ivSpecBits & 2)) ? 1 : 0,
					       (ivMatFxEnv && (ivSpecBits & 4) && !renderingWheel) ? 1 : 0,
					       vsOk ? "ok" : "FAIL",
					       vsC4[0], vsC4[1], vsC4[2],
					       vsC5[0], vsC5[1], vsC5[2],
					       vsC19[0], vsC19[1], vsC19[2],
					       vsC19[4], vsC19[5], vsC19[6], vsC19[7],
					       vsC21[0], vsC21[1], vsC21[2], vsC21[3],
					       vsC28[0],
					       psOk ? "ok" : "FAIL",
					       psC19[0], psC19[1], psC19[2], psC19[3],
					       psC19[4], psC19[5], psC19[6], psC19[7],
					       psC22[0], psC22[1], psC22[2], psC22[3],
					       psC22[4], psC22[5], psC22[6], psC22[7]);
				}
			}else if(gtaivVehicleVS){
				// Legacy fallback: frozen GTAIVVehicle_vs.cso needs identity
				// envXform/envmat + zero fxParams (its fresnel/env interpolator
				// then dies and stale s1 cannot wash the mesh white). UV smear
				// is an intrinsic shader limitation — see report.
				mainVsOk = vehBindVS(gtaivVehicleVS, "iv_legacy_vs");
				vehBindPS(gtaivVehiclePS, "iv_legacy_ps");
				ivBoundVs = gtaivVehicleVS;
				ivBoundPs = gtaivVehiclePS;
				static const float ivEnvXform[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
				static const float ivEnvMat[12] = {
					1.0f, 0.0f, 0.0f,
					0.0f, 1.0f, 0.0f,
					0.0f, 0.0f, 1.0f };
				static const float ivFxParams[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
				RwD3D9SetVertexShaderConstant(REG_envXform, ivEnvXform, 1);
				RwD3D9SetVertexShaderConstant(REG_envmat, ivEnvMat, 3);
				RwD3D9SetVertexShaderConstant(REG_fxParams, ivFxParams, 1);
				float psParams[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
				RwD3D9SetPixelShaderConstant(0, &fxParams, 1);
				RwD3D9SetPixelShaderConstant(1, psParams, 1);
			}else{
				// IV VS handle missing (PS is non-NULL by the branch above):
				// bind the PS2 pair instead of NULL, one line per pipe; a
				// missing PS2 pair too leaves mainVsOk = false -> no draw.
				if(dbglog_first("ivveh_missing"))
					dbglog("[IVFallback] %s missing - using PS2 pair (VS=%p PS=%p)",
					       "gtaivVehicleVS", gtaivVehicleVS, gtaivVehiclePS);
				mainVsOk = vehBindVS(vehiclePipeVS, "ivfallback_legacy_vs");
				void *fbPs = vehBindPS(simplePS, "ivfallback_legacy_ps");
				ivBoundVs = vehiclePipeVS;
				ivBoundPs = simplePS;
				mainVsOk = mainVsOk && fbPs;
				if(!mainVsOk && dbglog_first("ivveh_nopair"))
					dbglog("[IVFallback] %s also missing - draw skipped (VS=%p PS=%p)",
					       "PS2 pair", vehiclePipeVS, simplePS);
			}
		}else{
			mainVsOk = vehBindVS(vehiclePipeVS, "vehicle_vs");
			vehBindPS(simplePS, "vehicle_ps");
		}

		// [VehIVpost]: emitted only when D3D9RenderDual RETURNS. A logged
		// [VehIV] n= without its [VehIVpost] n= is the draw that hung.
		LONGLONG ivDrawQpc0 = 0;
		if(ivPath && ivTrace){
			LARGE_INTEGER q;
			QueryPerformanceCounter(&q);
			ivDrawQpc0 = q.QuadPart;
		}
		if(ivPath){
			// Fenced IV pre/draw sequence: a fault logs [VehIVfault] with the
			// stage (where=pre|draw) and returns from the callback instead of
			// propagating. Normal path is identical to the direct call.
			const char *ivSpanTex = (material->texture && material->texture->name)
				? material->texture->name : "";
			VehIvPreCtx preCtx;
			preCtx.idx = ivSpanIdx;
			preCtx.frame = (unsigned int)RWSRCGLOBAL(renderFrame);
			preCtx.atomic = atomic;
			preCtx.tex = ivSpanTex;
			preCtx.dual = config ? (int)config->dualPassVehicle : 0;
			preCtx.hdr = resEntryHeader;
			preCtx.inst = instancedData;
			preCtx.vs = ivBoundVs;
			preCtx.ps = ivBoundPs;
			preCtx.want = ivSpanLog ? 1 : 0;
			if(!vehIvFencePre(&preCtx)){
				if(ivTrace) vehIvFrameTail(atomic, ivCbQpc0);
				// Fault exit: unbind the shaders/textures the mesh loop left
				// bound (the callback's normal exit runs this same cleanup).
				vehiclePipe_cleanup();
				return;
			}
			if(!vehIvFenceDraw(preCtx.dual, resEntryHeader, instancedData,
			                   mainVsOk ? 1 : 0, ivSpanIdx, preCtx.frame,
			                   atomic, ivSpanTex, ivSpanLog ? 1 : 0)){
				if(ivTrace) vehIvFrameTail(atomic, ivCbQpc0);
				vehiclePipe_cleanup();
				return;
			}
		}else if(mainVsOk)
			D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);
		if(ivPath && ivTrace && vehIvReceiptWant(ivMeshIdx)){
			LARGE_INTEGER q;
			QueryPerformanceCounter(&q);
			const char *ivPostTex = (material->texture && material->texture->name)
				? material->texture->name : "";
			dbglog("[VehIVpost] n=%u frame=%u atomic=%p tex='%s' "
			       "matIn=(%.3f,%.3f,%.3f,%.3f) matOut=(%.3f,%.3f,%.3f) "
			       "draw=%d ticks=%lld",
			       ivMeshIdx, RWSRCGLOBAL(renderFrame), atomic, ivPostTex,
			       ivMatInR.red, ivMatInR.green, ivMatInR.blue, ivMatInR.alpha,
			       ivMatOutR.red, ivMatOutR.green, ivMatOutR.blue,
			       mainVsOk ? 1 : 0,
			       (long long)(q.QuadPart - ivDrawQpc0));
		}

		//
		// FX pass
		//
		if(noFx)
			continue;

		VehIvFxCtx fxCtx;
		fxCtx.atomic = atomic;
		fxCtx.material = material;
		fxCtx.resEntryHeader = resEntryHeader;
		fxCtx.instancedData = instancedData;
		fxCtx.state = &state;
		fxCtx.reflScalars = &reflScalars;
		fxCtx.fxParams = &fxParams;
		fxCtx.idx = ivSpanIdx;
		fxCtx.fxLog = (ivPath && ivSpanLog) ? 1 : 0;
		if(ivPath){
			// Fenced FX pass (where=fx): a fault is logged and the callback
			// returns instead of propagating.
			if(!vehIvFenceFx(&fxCtx)){
				if(ivTrace) vehIvFrameTail(atomic, ivCbQpc0);
				vehiclePipe_cleanup();
				return;
			}
		}else{
			vehPs2FxPass(&fxCtx);
		}
	}
	vehiclePipe_cleanup();
	if(ivTrace) vehIvFrameTail(atomic, ivCbQpc0);
}

void
CCustomCarEnvMapPipeline__CustomPipeRenderCB_Specular(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpAtomic *atomic;
	RwInt32	numMeshes;
	RwBool noFx;
	CustomEnvMapPipeMaterialData *envData;
	CustomEnvMapPipeAtomicData *atmEnvData;
	CustomSpecMapPipeMaterialData *specData;
	RpMaterial *material;
	RwUInt32 materialFlags;
	RwBool hasEnv1, hasEnv2, hasSpec, hasAlpha;
	struct {
		float fxSwitch;
		float shininess;
		float specularity;
		float lightmult;
	} fxParams = {};
	RwMatrix envmat;
	RwV4d envXform = { 0.0f, 0.0f, 0.0f, 0.0f };
	RwV3d eye;
	RwMatrix lightmat;
	float transform[16];
	memset(&fxParams, 0, sizeof(fxParams));

	atomic = (RpAtomic*)object;
	if(!repEntry || !atomic || !config)
		return;

	_rwD3D9EnableClippingIfNeeded(object, type);

	float colorscale = 1.0f;
	RwD3D9SetPixelShaderConstant(0, &colorscale, 1);

	pipeGetComposedTransformMatrix(atomic, transform);
	vehSanitizeMatrix16(transform);
	RwD3D9SetVertexShaderConstant(0, transform, 4);
	RwFrame *atomicFrame_spec = RpAtomicGetFrame(atomic);
	if(!atomicFrame_spec){ RwD3D9SetVertexShader(NULL); RwD3D9SetPixelShader(NULL); return; }
	RwMatrix *specLTM = RwFrameGetLTM(atomicFrame_spec);
	if(!specLTM || RwMatrixInvert(&lightmat, specLTM) == NULL){
		RwMatrixSetIdentity(&lightmat);
		if(dbglog_throttle("inv_lightmat_spec"))
			dbglog("[VEHICLE] spec: %s -> identity light matrix",
				specLTM ? "singular atomic LTM" : "atomic LTM NULL");
	}
	if(flags & rpGEOMETRYLIGHT)
		uploadLights(&lightmat);
	else
		uploadNoLights();

	vehiclePipe_setupResEntry(repEntry, &resEntryHeader, &instancedData, &numMeshes);

	VehicleRenderState state;
	vehiclePipe_saveRenderState(&state);

	noFx = CVisibilityPlugins__GetAtomicId(atomic) & 0x6000;
	fxParams.lightmult = CCustomCarEnvMapPipeline__m_EnvMapLightingMult;
	// Cross-pipe reflection master switches (matrix at the top of the file).
	const VehReflLegacyScalars reflScalars = vehResolveLegacyReflScalars();
	RwFrame *camFrame = Scene.camera ? RwCameraGetFrame(Scene.camera) : NULL;
	RwMatrix *camfrm = camFrame ? RwFrameGetLTM(camFrame) : NULL;
	if(camfrm)
		RwV3dTransformPoint(&eye, RwMatrixGetPos(camfrm), &lightmat);
	else
		eye = {0,0,0};
	eye.x = vehFiniteOr0(eye.x);
	eye.y = vehFiniteOr0(eye.y);
	eye.z = vehFiniteOr0(eye.z);
	RwD3D9SetVertexShaderConstant(REG_eyeSpec, &eye, 1);

	for(; numMeshes--; instancedData++){
		material = instancedData->material;
		if(!material) continue;

		if(!vehiclePipe_setupMaterial(instancedData, flags, &material, &hasAlpha))
			continue;

		bool specVsOk = vehBindVS(vehiclePipeVS, "spec_vehicle_vs");
		vehBindPS(simplePS, "spec_vehicle_ps");

		if(specVsOk)
			D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);

		//
		// FX pass
		//
		if(noFx)
			continue;

		materialFlags = *(RwUInt32*)&material->surfaceProps.specular;
		hasEnv1  = !!(materialFlags & 1);
		hasEnv2  = !!(materialFlags & 2);
		hasSpec  = !!(materialFlags & 4) && !renderingWheel;
		if(RpMatFXMaterialGetEffects(material) != rpMATFXEFFECTENVMAP){
			hasEnv1 = false;
			hasEnv2 = false;
			hasSpec = false;
		}

		int fxpass = 0;
		fxParams.shininess = 0.0f;
		fxParams.specularity = 0.0f;
		// Plugin-slot guard: a non-positive offset points outside the
		// material (same check the PS2 cb runs before the same macro).
		envData = (CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0)
			? *GETENVMAP(material) : NULL;
		specData = (CCustomCarEnvMapPipeline__ms_specularMapPluginOffset > 0)
			? *GETSPECMAP(material) : NULL;
		if(!envData){
			hasEnv1 = false;
			hasEnv2 = false;
		}
		if(!specData)
			hasSpec = false;
		if(hasEnv1){
			fxParams.fxSwitch = 1;
			fxParams.shininess = envData->GetShininess();
			CCustomCarEnvMapPipeline__SetupEnv(atomic, carfx_env1Frame, &carfx_env1Inv, &envmat);
			RwD3D9SetVertexShaderConstant(REG_envmat, &envmat, 3);
			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);	// is this needed?
			RwD3D9SetTexture(envData->texture, 1);
			CCustomCarEnvMapPipeline__Env1Xform(&envmat, envData, &envXform.x);
			envXform.z = envData->GetScaleX();
			envXform.w = envData->GetScaleY();
			fxpass = 1;
		}else if(hasEnv2){
			fxParams.fxSwitch = 2;
			fxParams.shininess = envData->GetShininess();
			CCustomCarEnvMapPipeline__SetupEnv(atomic, carfx_env2Frame, &carfx_env2Inv, &envmat);
			RwD3D9SetVertexShaderConstant(REG_envmat, &envmat, 3);
			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);	// is this needed?
			RwD3D9SetTexture(envData->texture, 1);
			atmEnvData = CCustomCarEnvMapPipeline__AllocEnvMapPipeAtomicData(atomic);
			if(!atmEnvData){
				dbglog("SPEC_CB: atmEnvData NULL (pool full), skipping env2 for atomic %p", atomic);
				// Same skip-path leak as the PS2 cb: restore TEXTUREADDRESS
				// before bypassing fxAdditiveBlend.
				vehiclePipe_restoreTextureAddress(&state);
				goto skip_fx_spec;
			}
			CCustomCarEnvMapPipeline__Env2Xform(atomic, &envmat, envData, atmEnvData, &envXform.x);
			envXform.z = envData->GetScaleX();
			envXform.w = envData->GetScaleY();
			fxpass = 1;
		}

		// main_specCarFx reads c31 (envXform) and c32-c34 (envmat) whether or
		// not the env branches are taken - fxc keeps both sides of the
		// fxSwitch select (mul/mad on c32/c33/c34, c31.xy/.y/.zw). On the
		// spec-only path neither env branch ran, so those registers still held
		// the previous draw's values (or stack garbage on the first one) and a
		// NaN there reaches Texcoord0 and the env sample. Upload a defined
		// neutral: identity envmat, zero envXform.
		if(hasSpec && !hasEnv1 && !hasEnv2){
			static const float envmatIdentity[12] = {
				1.0f, 0.0f, 0.0f, 0.0f,
				0.0f, 1.0f, 0.0f, 0.0f,
				0.0f, 0.0f, 1.0f, 0.0f };
			RwD3D9SetVertexShaderConstant(REG_envmat, envmatIdentity, 3);
			envXform.x = envXform.y = envXform.z = envXform.w = 0.0f;
		}

		// Same env master knobs as the Modern/Env paths (defaults are exact
		// no-ops, see vehScaleIfNot1).
		if(hasEnv1 || hasEnv2){
			fxParams.shininess = vehScaleIfNot1(fxParams.shininess, reflScalars.envIntensity);
			fxParams.shininess = vehScaleIfNot1(fxParams.shininess, reflScalars.envShininessMult);
		}

		if(hasSpec){
			fxParams.specularity = vehScaleIfNot1(specData->specularity, reflScalars.envSpecularityMult);
			fxpass = 1;
		}
		fxParams.shininess = vehFiniteOr0(fxParams.shininess);
		fxParams.specularity = vehFiniteOr0(fxParams.specularity);
		envXform.x = vehFiniteOr0(envXform.x);
		envXform.y = vehFiniteOr0(envXform.y);
		envXform.z = vehFiniteOr0(envXform.z);
		envXform.w = vehFiniteOr0(envXform.w);

		if(fxpass){
			if(vehBindVS(specCarFxVS, "speccarfx_vs")){
				vehBindPS(specCarFxPS, "speccarfx_ps");

				RwD3D9SetVertexShaderConstant(REG_fxParams, &fxParams, 1);
				RwD3D9SetVertexShaderConstant(REG_envXform, &envXform, 1);

				vehiclePipe_fxAdditiveBlend(resEntryHeader, instancedData, &state);
			}else
				vehiclePipe_restoreTextureAddress(&state);
		}
	skip_fx_spec:
		;
	}
	vehiclePipe_cleanup();
}

void
CCustomCarEnvMapPipeline__CustomPipeRenderCB_Xbox(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpAtomic *atomic;
	RwBool lighting, blownUp;
	RwInt32	numMeshes;
	RwBool noFx;
	CustomEnvMapPipeMaterialData *envData;
	CustomEnvMapPipeAtomicData *atmEnvData;
	RpMaterial *material;
	RwUInt32 materialFlags;
	RwBool hasEnv1, hasEnv2, hasSpec, hasAlpha;
	D3DMATRIX worldMat, worldITMat, viewMat, projMat;
	float envSwitch;
	float specularity;

	atomic = (RpAtomic*)object;
	if(!repEntry || !atomic || !config) return;

	_rwD3D9EnableClippingIfNeeded(object, type);

	RwFrame *atomicFrame_xbox = RpAtomicGetFrame(atomic);
	if(!atomicFrame_xbox) return;

	// Save render state at entry
	VehicleRenderState xboxState;
	vehiclePipe_saveRenderState(&xboxState);
	RwBool xboxZwrite;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &xboxZwrite);

	noFx = !!(CVisibilityPlugins__GetAtomicId(atomic) & 0x6000);
	// pDirect is NULL before the sun exists (the rest of this cb guards it at
	// the frame/LTM/colour reads below); RpLightGetFlags dereferences it.
	const RwUInt32 directFlags = pDirect ? RpLightGetFlags(pDirect) : 0;
	blownUp = !((directFlags & rpLIGHTLIGHTATOMICS) == 0 ||
	           (CVisibilityPlugins__GetAtomicId(atomic) & 0x4000) == 0);

	// Cross-pipe reflection master switches (matrix at the top of the file).
	// The Xbox path is FFP: env strength is D3DRS_TEXTUREFACTOR, there is no
	// shininess term, so envShininessMult has no consumer here.
	const VehReflLegacyScalars reflScalars = vehResolveLegacyReflScalars();

	RwD3D9SetPixelShader(NULL);
	bool xboxCarVsOk = vehBindVS(xboxCarVS, "xboxcar_vs");

	RwD3D9GetTransform(D3DTS_WORLD, &worldMat);
	RwD3D9GetTransform(D3DTS_VIEW, &viewMat);
	RwD3D9GetTransform(D3DTS_PROJECTION, &projMat);
	vehSanitizeMatrix16((float*)&worldMat);
	vehSanitizeMatrix16((float*)&viewMat);
	vehSanitizeMatrix16((float*)&projMat);
	RwD3D9SetVertexShaderConstant(LOC_World,(void*)&worldMat,4);
	RwD3D9SetVertexShaderConstant(LOC_View,(void*)&viewMat,4);
	RwD3D9SetVertexShaderConstant(LOC_Proj,(void*)&projMat,4);
	RwMatrix *xboxLTM = RwFrameGetLTM(atomicFrame_xbox);
	if(xboxLTM)
		_rwD3D9VSSetActiveWorldMatrix(xboxLTM);
	_rwD3D9VSGetInverseWorldMatrix((void *)&worldITMat);
	vehSanitizeMatrix16((float*)&worldITMat);
	RwD3D9SetVertexShaderConstant(LOC_WorldIT,(void*)&worldITMat,4);

	RwFrame *camFrame = Scene.camera ? RwCameraGetFrame(Scene.camera) : NULL;
	RwMatrix *camfrm = camFrame ? RwFrameGetLTM(camFrame) : NULL;
	RwV3d eyePos = {0, 0, 0};
	if(camfrm)
		eyePos = *RwMatrixGetPos(camfrm);
	eyePos.x = vehFiniteOr0(eyePos.x);
	eyePos.y = vehFiniteOr0(eyePos.y);
	eyePos.z = vehFiniteOr0(eyePos.z);
	RwD3D9SetVertexShaderConstant(LOC_eye, (void*)&eyePos, 1);

	RwFrame *pDirectFrame = pDirect ? RpLightGetFrame(pDirect) : NULL;
	RwMatrix *pDirectLTM = pDirectFrame ? RwFrameGetLTM(pDirectFrame) : NULL;
	RwV3d sunDir = {0, 0, 0};
	if(pDirectLTM)
		sunDir = *RwMatrixGetAt(pDirectLTM);
	sunDir.x = vehFiniteOr0(sunDir.x);
	sunDir.y = vehFiniteOr0(sunDir.y);
	sunDir.z = vehFiniteOr0(sunDir.z);
	RwD3D9SetVertexShaderConstant(LOC_sunDir, (void*)&sunDir, 1);
	{
		float sunCol[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// == black4f when pDirect is NULL
		if(pDirect){
			sunCol[0] = vehFiniteOr0(pDirect->color.red);
			sunCol[1] = vehFiniteOr0(pDirect->color.green);
			sunCol[2] = vehFiniteOr0(pDirect->color.blue);
			sunCol[3] = vehFiniteOr0(pDirect->color.alpha);
		}
		RwD3D9SetVertexShaderConstant(LOC_sunDiff, sunCol, 1);
	}

	// Interior/garage dampening for ambient
	extern int* CGame__currArea;
	// Null guard matches uploadLights()/EnvPBR: a stale global reads as
	// exterior, never faults.
	bool isInterior = CGame__currArea && *CGame__currArea != 0;
	// vehicle-lamp-lighting (darkening-disable.md §2.7 residual 1): the
	// position-dependent NO_RAIN darkening class is KILLED. isSheltered used
	// CCullZones::PlayerNoRain() (tunnels/awnings/bridges/garages) to multiply
	// the PBR vehicle ambient by 0.55, so cars went dark under cover while the
	// road and peds beside them kept full light. Neutralised: false, the
	// dampening block is deleted, CCullZones::PlayerNoRain() is no longer
	// called here at all (vehicles now receive the same ambient as roads/peds).
	const bool isSheltered = false;
	// PBR floored ambient: main_xboxCar (c25 = sunAmb) consumes this as its
	// ONLY ambient (amb = sunAmb * surfAmb * matCol), so the un-floored
	// timecycle value left a vehicle unlit black while the world was lit.
	// Dir column (c23/c24) contract is untouched.
	RwRGBAReal ambColor = GetTimecycleAmbientPBR();
	// One throttled receipt when the floor actually raised the value.
	if(dbglog_throttle("VehAmb")){
		RwRGBAReal ambRaw = GetTimecycleAmbient();
		if(ambColor.red > ambRaw.red || ambColor.green > ambRaw.green || ambColor.blue > ambRaw.blue)
			dbglog("[VehAmb] pipe raw=(%.3f,%.3f,%.3f) floored=(%.3f,%.3f,%.3f)",
				ambRaw.red, ambRaw.green, ambRaw.blue,
				ambColor.red, ambColor.green, ambColor.blue);
	}
	// Hard anti-black floor on top of the OPT-IN PBR floor: pbrAmbientFloor
	// defaults to 0 and can be switched off, and vehPrelightFallback is a
	// legal 0 = "off", so nothing above guarantees this draw any light.
	// main_xboxCar has no other ambient source, so lift the value that is
	// actually uploaded to kNightAmbientFloor (0.35, the same night minimum
	// pipelinecommon.cpp keeps). Applied BEFORE the shelter dampening so an
	// interior/garage still ends up darker than the open street.
	RwRGBAReal ambBeforeHardFloor = ambColor;
	VehLiftAmbientToFloor(ambColor, 0.35f);
	if(dbglog_throttle("VehAmb2") &&
	   (ambColor.red > ambBeforeHardFloor.red ||
	    ambColor.green > ambBeforeHardFloor.green ||
	    ambColor.blue > ambBeforeHardFloor.blue))
		dbglog("[VehAmb2] hard floor pre=(%.3f,%.3f,%.3f) post=(%.3f,%.3f,%.3f)",
			ambBeforeHardFloor.red, ambBeforeHardFloor.green, ambBeforeHardFloor.blue,
			ambColor.red, ambColor.green, ambColor.blue);
	if(isSheltered){
		// KILLED (vehicle-lamp-lighting): was ambient x0.55 inside NO_RAIN
		// volumes. isSheltered is a compile-time false; nothing here.
	}
	ambColor.red   = vehFiniteOr0(ambColor.red);
	ambColor.green = vehFiniteOr0(ambColor.green);
	ambColor.blue  = vehFiniteOr0(ambColor.blue);
	ambColor.alpha = 0.0f;	// GetTimecycleAmbient() never writes alpha: no stack garbage in c25.w
	RwD3D9SetVertexShaderConstant(LOC_sunAmb, &ambColor, 1);

	RwD3D9GetRenderState(D3DRS_LIGHTING, &lighting);

	vehiclePipe_setupResEntry(repEntry, &resEntryHeader, &instancedData, &numMeshes);

	for(; numMeshes--; instancedData++){
		material = instancedData->material;
		if(!material)
			continue;

		if(instancedData->material->color.alpha == 0)
			continue;

		envSwitch = 1;
		materialFlags = *(RwUInt32*)&material->surfaceProps.specular;

		hasEnv1  = (materialFlags & 1) && !noFx;
		hasEnv2  = (materialFlags & 2) && !noFx && (flags & rpGEOMETRYTEXTURED2);
		hasSpec  = (materialFlags & 4) && !noFx && !renderingWheel;
		// Same MatFX-effect guard as the PS2/spec/leeds/mobile/Env callbacks:
		// the flag bits can be set on a non-envmap effect, where envData
		// below would be invalid.
		if(RpMatFXMaterialGetEffects(material) != rpMATFXEFFECTENVMAP){
			hasEnv1 = false;
			hasEnv2 = false;
			hasSpec = false;
		}

		hasAlpha = instancedData->vertexAlpha != 0 || instancedData->material->color.alpha != 255;
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)hasAlpha);
		// Layer-(2) mirror — same class as setupMaterial/Env: this cb also
		// draws through D3D9RenderDual (:1396), whose pass gate reads
		// RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE). Without the driver-
		// cache write a mesh whose rw value was already set leaves L2 at the
		// forced FALSE baseline and draws unblended.
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, hasAlpha ? TRUE : FALSE);

		RwD3D9SetTexture(NULL, 1);
		// Deterministic FFP baseline: non-env meshes must not inherit
		// stage1/stage2 color ops from a previous mesh or pipeline (with s1
		// unbound above, an inherited MULTIPLYADD would blend against an
		// undefined texel -> nondeterministic colours). The env branches
		// below re-enable stage1 and force stage2 off themselves.
		RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
		RwD3D9SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

		specularity = 0.0f;
		if(hasSpec && !blownUp){
			envSwitch = 4;
			specularity = vehScaleIfNot1(CCustomCarEnvMapPipeline__m_EnvMapLightingMult * 1.8f,
			                             reflScalars.envSpecularityMult);
			if(specularity > 1.0f) specularity = 1.0f;
		}

		// Plugin-slot guard: a non-positive offset would read outside the
		// material (same check the PS2 cb runs before the same macro).
		envData = (CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0)
			? *GETENVMAP(material) : NULL;
		// Plugin datum can be NULL even when the flag bit is set.
		if(!envData){
			hasEnv1 = false;
			hasEnv2 = false;
		}
		if(blownUp){
			if(hasEnv2)
				envSwitch = 3;
		}else if(hasEnv1){
			envSwitch = 5;
			if(!hasSpec) envSwitch = 2;
			static D3DMATRIX texMat;
			float trans[2];
			RwInt32 tfactor;

			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);
			texMat._11 = envData->GetScaleX();
			texMat._22 = envData->GetScaleY();
			texMat._33 = 1.0f;
			texMat._44 = 1.0f;
			CCustomCarEnvMapPipeline__Env1Xform_PC(atomic, envData, trans);
			texMat._31 = trans[0];
			texMat._32 = trans[1];
			RwD3D9SetVertexShaderConstant(LOC_Texture, (void*)&texMat, 4);
			RwD3D9SetTexture(envData->texture, 1);
			// Master env intensity on the FFP env brightness (default 1.0
			// keeps the literal product bit-identical).
			tfactor = (RwInt32)vehScaleIfNot1(CCustomCarEnvMapPipeline__m_EnvMapLightingMult * 96.0f,
			                                 reflScalars.envIntensity);
			if(tfactor > 255)
				tfactor = 255;
			RwD3D9SetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_XRGB(tfactor,tfactor,tfactor));
			RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MULTIPLYADD);
			RwD3D9SetTextureStageState(1, D3DTSS_COLORARG0, D3DTA_CURRENT);
			RwD3D9SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
			RwD3D9SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_TFACTOR);
			RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
			RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
			RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
			RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
		}else if(hasEnv2){
			envSwitch = 6;
			if(!hasSpec) envSwitch = 3;
			static D3DMATRIX texMat;
			float trans[2] = { 0, 0 };
			RwInt32 tfactor;

			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);
			atmEnvData = CCustomCarEnvMapPipeline__AllocEnvMapPipeAtomicData(atomic);
			if(!atmEnvData){
				dbglog("XBOX_CB: atmEnvData NULL (pool full), skipping env2 for atomic %p", atomic);
				goto skip_fx_xbox;
			}
			CCustomCarEnvMapPipeline__Env2Xform_PC(atomic, envData, atmEnvData, trans);
			texMat._11 = 1.0f;
			texMat._22 = 1.0f;
			texMat._33 = 1.0f;
			texMat._44 = 1.0f;
			texMat._31 = trans[0];
			texMat._32 = trans[1];
			RwD3D9SetVertexShaderConstant(LOC_Texture, (void*)&texMat, 4);
			RwD3D9SetTexture(envData->texture, 1);
			tfactor = (RwInt32)vehScaleIfNot1(CCustomCarEnvMapPipeline__m_EnvMapLightingMult * 24.0f,
			                                 reflScalars.envIntensity);
			if(tfactor > 255) tfactor = 255;
			RwD3D9SetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(tfactor,255,255,255));
			RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_BLENDFACTORALPHA);
			RwD3D9SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
			RwD3D9SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
			RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
			RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
			RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
			RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
			RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
		}
	skip_fx_xbox:

		RwD3D9SetVertexShaderConstant(LOC_envSwitch, (void*)&envSwitch, 1);

		SetupMaterial_Xbox(material, lighting, flags, blownUp, specularity);

		if(flags & (rxGEOMETRY_TEXTURED2 | rxGEOMETRY_TEXTURED)){
			RwD3D9SetTexture(vehMaterialTexture(material), 0);
			RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
			RwD3D9SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
			RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
			RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
			RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
			RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
		}else{
			RwD3D9SetTexture(NULL, 0);
			RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
			RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
			RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
			RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
		}
		if(xboxCarVsOk)
			D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);
	}
	RwD3D9SetVertexShader(NULL);
	RwD3D9SetPixelShader(NULL);
	// LEAVES-BOUND: the env branches bind s1 (:1406/:1440) and nothing
	// unbound it at exit (this cb does not route through cleanup()).
	RwD3D9SetTexture(NULL, 1);
	RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
	RwD3D9SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	// Restore render state
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)xboxState.alphafunc);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)xboxState.src);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)xboxState.dst);
	RwRenderStateSet(rwRENDERSTATEFOGCOLOR, (void*)xboxState.fog);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)xboxZwrite);
	// D3DRS_TEXTUREFACTOR is set by both env branches (:1410/:1443) and was
	// never handed back; xboxState snapshotted it at cb entry.
	RwD3D9SetRenderState(D3DRS_TEXTUREFACTOR, xboxState.texturefactor);
	// Same TEXTUREADDRESS leak class as the PS2/spec cb (sets at :1325/:1354
	// pushed WRAP through the rw cache only). This cb never routes through
	// vehiclePipe_fxAdditiveBlend, so restore L1 here; the L3 sampler state
	// is re-authored by RW's own texture-apply on every later bind.
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)xboxState.textureaddress);
	if(d3d9device){
		for(int i = 0; i < 3; i++){
			d3d9device->SetSamplerState(i, D3DSAMP_ADDRESSU, xboxState.sampU[i]);
			d3d9device->SetSamplerState(i, D3DSAMP_ADDRESSV, xboxState.sampV[i]);
		}
		d3d9device->SetRenderState(D3DRS_TEXTUREFACTOR, xboxState.texturefactor);
	}
}



void
CCustomCarEnvMapPipeline__CustomPipeRenderCB_leeds(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpAtomic *atomic;
	RwInt32	numMeshes;
	RwBool noFx;
	CustomEnvMapPipeMaterialData *envData;
	RpMaterial *material;
	RwUInt32 materialFlags;
	RwBool hasEnv, hasAlpha;
	struct {
		float fxSwitch;
		float shininess;
		float specularity;
		float lightmult;
	} fxParams = {};
	float envmat[16];
	RwV3d eye;
	RwMatrix lightmat;
	float transform[16];
	memset(&fxParams, 0, sizeof(fxParams));

	atomic = (RpAtomic*)object;
	if(!repEntry || !atomic || !config) return;

	RwFrame *atomicFrame_leeds = RpAtomicGetFrame(atomic);
	if(!atomicFrame_leeds) return;

	_rwD3D9EnableClippingIfNeeded(object, type);

	float colorscale = 1.0f;
	RwD3D9SetPixelShaderConstant(0, &colorscale, 1);

	pipeGetComposedTransformMatrix(atomic, transform);
	vehSanitizeMatrix16(transform);
	RwD3D9SetVertexShaderConstant(0, transform, 4);
	RwMatrix *leedsLTM = RwFrameGetLTM(atomicFrame_leeds);
	if(!leedsLTM || RwMatrixInvert(&lightmat, leedsLTM) == NULL){
		RwMatrixSetIdentity(&lightmat);
		if(dbglog_throttle("inv_lightmat_leeds"))
			dbglog("[VEHICLE] leeds: %s -> identity light matrix",
				leedsLTM ? "singular atomic LTM" : "atomic LTM NULL");
	}
	if(flags & rpGEOMETRYLIGHT)
		uploadLights(&lightmat);
	else
		uploadNoLights();

	vehiclePipe_setupResEntry(repEntry, &resEntryHeader, &instancedData, &numMeshes);

	VehicleRenderState state;
	vehiclePipe_saveRenderState(&state);
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &state.fog);	// Leeds saves fog enable, not fog color

	noFx = CVisibilityPlugins__GetAtomicId(atomic) & 0x6000;
	fxParams.lightmult = CCustomCarEnvMapPipeline__m_EnvMapLightingMult;
	// Cross-pipe reflection master switches (matrix at the top of the file).
	const VehReflLegacyScalars reflScalars = vehResolveLegacyReflScalars();
	RwFrame *camFrame = Scene.camera ? RwCameraGetFrame(Scene.camera) : NULL;
	RwMatrix *camfrm = camFrame ? RwFrameGetLTM(camFrame) : NULL;
	if(camfrm)
		RwV3dTransformPoint(&eye, RwMatrixGetPos(camfrm), &lightmat);
	else
		eye = {0,0,0};
	eye.x = vehFiniteOr0(eye.x);
	eye.y = vehFiniteOr0(eye.y);
	eye.z = vehFiniteOr0(eye.z);
	RwD3D9SetVertexShaderConstant(REG_eye, &eye, 1);

	pipeGetLeedsEnvMapMatrix(atomic, envmat);
	vehSanitizeMatrix12(envmat);
	RwD3D9SetVertexShaderConstant(REG_envmat, &envmat, 3);
	RwD3D9SetVertexShaderConstant(REG_envtexmat, &envtexmat, 4);

	for(; numMeshes--; instancedData++){
		if(!vehiclePipe_setupMaterial(instancedData, flags, &material, &hasAlpha))
			continue;
		// Leeds-specific: clamp surfProps[0]. Same zero-init rationale as
		// vehiclePipe_setupMaterial — [1] was never written, so VS c20.y got
		// stack garbage on this path too.
		float surfProps[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		surfProps[0] = vehFiniteOr0(material->surfaceProps.ambient);
		if(surfProps[0] > 0.1f && surfProps[0] < 1.0f)
			surfProps[0] = 1.0f;
		surfProps[2] = vehFiniteOr0(material->surfaceProps.diffuse);
		surfProps[3] = !!(flags & rpGEOMETRYPRELIT);
		RwD3D9SetVertexShaderConstant(REG_surfProps, surfProps, 1);

		bool leedsVsOk = vehBindVS(vehiclePipeVS, "leeds_vehicle_vs");
		vehBindPS(simplePS, "leeds_vehicle_ps");

		if(leedsVsOk)
			D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);

		//
		// FX pass
		//
		materialFlags = *(RwUInt32*)&material->surfaceProps.specular;
		hasEnv  = !!(materialFlags & 3);
		if(RpMatFXMaterialGetEffects(material) != rpMATFXEFFECTENVMAP)
			hasEnv = false;
		if(noFx || !hasEnv)
			continue;

		bool leedsFxVsOk = vehBindVS(leedsCarFxVS, "leedscarfx_vs");

		envData = (CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0)
			? *GETENVMAP(material) : NULL;

		fxParams.lightmult = 1.0f;
		fxParams.shininess = envData ? envData->GetShininess() * 3.0f *
			(config ? config->leedsShininessMult : 1.0f) : 0.0f;
		// Master env knobs on top of the Leeds-specific tunable (all exactly
		// 1.0 at shipped defaults -> bit-identical). Applied before the
		// existing clamp so the shader's 0..1 contract is preserved.
		fxParams.shininess = vehScaleIfNot1(fxParams.shininess, reflScalars.envIntensity);
		fxParams.shininess = vehScaleIfNot1(fxParams.shininess, reflScalars.envShininessMult);
		// Ordered/NaN-safe clamp: NaN fails both comparisons and would reach
		// the VS constant untouched.
		if(!(fxParams.shininess <= 1.0f))
			fxParams.shininess = 1.0f;
		if(!(fxParams.shininess >= 0.0f))
			fxParams.shininess = 0.0f;
		fxParams.shininess *= 0.5f;

		RwD3D9SetVertexShaderConstant(REG_fxParams, &fxParams, 1);

		RwD3D9SetTexture(reflectionTex, 0);

		// Snapshot the rw-side VERTEXALPHA that setupMaterial just programmed,
		// so the FX pass can hand it back on every exit path (same discipline
		// as vehiclePipe_fxAdditiveBlend).
		RwUInt32 savedVtxAlpha = FALSE;
		RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &savedVtxAlpha);

		DWORD leedsDstBlend = (config->vehiclePipe == 6)	// VCS
			? D3DBLEND_INVSRCALPHA : D3DBLEND_ONE;

		// Z depth state is zstate.h's: capture the entry triple before forcing
		// ZWRITE off and restore it in the __finally fence below. The
		// rwRENDERSTATEZWRITEENABLE writes stay - layer 1 (rw cache) has no
		// ZState API.
		ZState zEntry;
		ZState_Save(&zEntry);

		// Three-layer doctrine (rw cache L1 + RwD3D9SetRenderState L2 + device
		// L3): this block used to poke ONLY the rw cache, so an applied[]-gated
		// no-op could leave L2/L3 on the previous mesh's blend/zwrite while the
		// cache claimed the FX values — the ZWRITE desyncs the drift log kept
		// repairing. Every state is forced through all three layers.
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
		RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_ALWAYS);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwD3D9SetRenderState(D3DRS_FOGENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		ZState_ForceZWrite(FALSE, "veh_leedsFx");
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, (RwUInt32)D3DBLEND_SRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND,
			(void*)(config->vehiclePipe == 6 ? rwBLENDINVSRCALPHA : rwBLENDONE));
		RwD3D9SetRenderState(D3DRS_DESTBLEND, (RwUInt32)leedsDstBlend);
		if(d3d9device){
			d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
			d3d9device->SetRenderState(D3DRS_FOGENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
			d3d9device->SetRenderState(D3DRS_DESTBLEND, leedsDstBlend);
		}

		// Fenced draw: EVERY state forced for this FX pass (ZWRITE + the
		// alpha/blend/fog bundle) is handed back on the normal return AND on
		// a fault (the exception keeps unwinding afterwards). The restore sat
		// after the fence before, so a fault inside the draw left
		// ALPHABLENDENABLE/ONE-ONE/VERTEXALPHA=TRUE/FOG off behind.
		bool leedsDraw = leedsFxVsOk != 0;
		__try {
			if(leedsDraw)
				D3D9Render(resEntryHeader, instancedData);
		} __finally {
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)state.zwrite);
			ZState_Restore(&zEntry, "veh_leedsFx");
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)state.dst);
			RwD3D9SetRenderState(D3DRS_DESTBLEND, vehiclePipe_blendToD3D(state.dst, D3DBLEND_INVSRCALPHA));
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)state.src);
			RwD3D9SetRenderState(D3DRS_SRCBLEND, vehiclePipe_blendToD3D(state.src, D3DBLEND_SRCALPHA));
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)state.fog);
			RwD3D9SetRenderState(D3DRS_FOGENABLE, (RwUInt32)(state.fog != 0));
			RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)state.alphafunc);
			RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)state.alphafunc));
			// Close the VERTEXALPHA=TRUE leak through all three layers (L1 read
			// back per mesh; L2 is what D3D9RenderDual's gate reads). The FX
			// states are only written on the single path that reaches this
			// restore — the noFx/!hasEnv `continue` above happens before any of
			// them — so this covers all exit paths.
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)savedVtxAlpha);
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, savedVtxAlpha ? TRUE : FALSE);
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_DESTBLEND, vehiclePipe_blendToD3D(state.dst, D3DBLEND_INVSRCALPHA));
				d3d9device->SetRenderState(D3DRS_SRCBLEND, vehiclePipe_blendToD3D(state.src, D3DBLEND_SRCALPHA));
				d3d9device->SetRenderState(D3DRS_FOGENABLE, state.fog != 0 ? TRUE : FALSE);
				d3d9device->SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)state.alphafunc));
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, savedVtxAlpha ? TRUE : FALSE);
			}
		}
	}
	vehiclePipe_cleanup();
}

void
CCustomCarEnvMapPipeline__CustomPipeRenderCB_mobile(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpAtomic *atomic;
	RwInt32	numMeshes;
	RwBool noFx;
	CustomEnvMapPipeMaterialData *envData;
	RpMaterial *material;
	RwUInt32 materialFlags;
	RwBool hasEnv1, hasEnv2, hasSpec, hasAlpha;
	struct {
		float fxSwitch;
		float shininess;
		float specularity;
		float lightmult;
	} fxParams = {};
	RwV3d eye;
	RwMatrix lightmat;
	float transform[16];
	memset(&fxParams, 0, sizeof(fxParams));

	atomic = (RpAtomic*)object;
	if(!repEntry || !atomic || !config) return;

	RwFrame *atomicFrame_m = RpAtomicGetFrame(atomic);
	if(!atomicFrame_m) return;

	_rwD3D9EnableClippingIfNeeded(object, type);

	float colorscale = 1.0f;
	RwD3D9SetPixelShaderConstant(0, &colorscale, 1);

	pipeGetComposedTransformMatrix(atomic, transform);
	vehSanitizeMatrix16(transform);
	RwD3D9SetVertexShaderConstant(0, transform, 4);
	RwMatrix *mLTM = RwFrameGetLTM(atomicFrame_m);
	if(!mLTM || RwMatrixInvert(&lightmat, mLTM) == NULL){
		RwMatrixSetIdentity(&lightmat);
		if(dbglog_throttle("inv_lightmat_mobile"))
			dbglog("[VEHICLE] mobile: singular atomic LTM -> identity light matrix");
	}
	if(flags & rpGEOMETRYLIGHT)
		uploadLights(&lightmat);
	else
		uploadNoLights();

	vehiclePipe_setupResEntry(repEntry, &resEntryHeader, &instancedData, &numMeshes);

	noFx = CVisibilityPlugins__GetAtomicId(atomic) & 0x6000;
	fxParams.lightmult = CCustomCarEnvMapPipeline__m_EnvMapLightingMult;
	// Cross-pipe reflection master switches (matrix at the top of the file).
	const VehReflLegacyScalars reflScalars = vehResolveLegacyReflScalars();

	RwCamera *curCam_m = (RwCamera*)RWSRCGLOBAL(curCamera);
	if(curCam_m){
		RwFrame *cf_m = RwCameraGetFrame(curCam_m);
		if(cf_m){
			RwMatrix *cmLTM_m = RwFrameGetLTM(cf_m);
			if(cmLTM_m) eye = cmLTM_m->pos;
			else eye = {0,0,0};
		} else eye = {0,0,0};
	} else eye = {0,0,0};
	eye.x = vehFiniteOr0(eye.x);
	eye.y = vehFiniteOr0(eye.y);
	eye.z = vehFiniteOr0(eye.z);
	RwD3D9SetVertexShaderConstant(REG_eye, &eye, 1);
	float worldmat[16];
	if(mLTM){
		RwToD3DMatrix(worldmat, mLTM);
		vehSanitizeMatrix16(worldmat);
	}else
		memset(worldmat, 0, sizeof(worldmat));
	RwD3D9SetVertexShaderConstant(31, worldmat, 4);	// world mat


	// Try to get mobile direct color
	float c[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	if(pDirect){
		c[0] = pDirect->color.red * 1.28f * 1.5f;
		c[1] = pDirect->color.green * 1.28f * 1.5f;
		c[2] = pDirect->color.blue * 1.28f * 1.5f;
	}
	c[0] = vehFiniteOr0(c[0]);
	c[1] = vehFiniteOr0(c[1]);
	c[2] = vehFiniteOr0(c[2]);
	RwD3D9SetVertexShaderConstant(REG_directCol, (void*)c, 1);


	for(; numMeshes--; instancedData++){
		if(!vehiclePipe_setupMaterial(instancedData, flags, &material, &hasAlpha))
			continue;
		bool mobileVsOk = true;
		bool lighttex = material->texture && strstr(material->texture->name, "vehiclelights");

		materialFlags = *(RwUInt32*)&material->surfaceProps.specular;
		hasEnv1  = !!(materialFlags & 1);
		hasEnv2  = !!(materialFlags & 2);
		hasSpec  = !!(materialFlags & 4) && !renderingWheel;
		if(noFx || RpMatFXMaterialGetEffects(material) != rpMATFXEFFECTENVMAP){
			hasEnv1 = false;
			hasEnv2 = false;
			hasSpec = false;
		}
		// Try to get rid of reflections on light textures, not perfect but they don't look too nice
		if(lighttex){
			hasEnv1 = false;
			hasEnv2 = false;
		}
		envData = (CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0)
			? *GETENVMAP(material) : NULL;

		if(hasEnv1 || hasEnv2 || hasSpec){
			float shininess = envData ? envData->GetShininess() : 0.0f;
			shininess = vehFiniteOr0(shininess);

			if(!hasAlpha){
				float sum = material->color.red + material->color.green + material->color.blue;
				float envmult = (255.0f - sum)*2.0f/255.0f;
				if(envmult <= 1.0f){
					if(material->color.red == 255)
						envmult = 1.0f;
					else{
						envmult = (sum/600.0f) * (sum/600.0f);
						if(envmult <= 1.0f)
							envmult = 1.0f;
					}
				}
				shininess *= envmult;
			}

			//shininess *= 1.5f;	// this only happens for the LQ env map

			// the window effect seems to be a bit overblown in the mobile version
			// on ps3 it looks a bit more pleasant
			if(hasAlpha)
			//	shininess *= 5.0f;	// mobile
				shininess *= 2.5f*fxParams.lightmult;	// see if this works out

			// Ordered clamps double as the NaN guard (NaN fails both tests).
			if(!(shininess <= 0.32f)) shininess = 0.32f;
			if(!(shininess >= 0.01f)) shininess = 0.01f;
			shininess *= 1.4f;

			// shininess *= 0.5f;	// not sure if this is done or not, i think not

			fxParams.shininess = (hasEnv1 || hasEnv2) ? shininess : 0.0f;
			// lets have some more specularity, our light seems to be a bit
			// darker so compensate for that
			fxParams.specularity = hasSpec ? shininess*1.5f : 0.0f;
			// Cross-pipe master knobs (exact no-ops at shipped defaults).
			fxParams.shininess = vehScaleIfNot1(fxParams.shininess, reflScalars.envIntensity);
			fxParams.shininess = vehScaleIfNot1(fxParams.shininess, reflScalars.envShininessMult);
			fxParams.specularity = vehScaleIfNot1(fxParams.specularity, reflScalars.envSpecularityMult);
			// DEAD CODE: fxParams.lightmult (c30.w) is uploaded here but the
			// mobile VS (mobileVehicleVS) defines lightmult without using it,
			// and the mobile PS (main_mobileVehicle) only reads fxParams.y.
			// The C++ usage at line 1344 (shininess *= 2.5f*lightmult) is live,
			// but the .w component of the uploaded constant is never consumed.
			RwD3D9SetVertexShaderConstant(REG_fxParams, &fxParams, 1);
			// The COMPILED mobileVehiclePS.cso reads fxParams at PS c1
			// (c1.y = env lerp factor, verified via fxc /dumpbin), NOT at
			// REG_fxParams (30). Uploading to c30 left c1 holding stale
			// cross-frame postfx values — lerp extrapolated toward the env
			// map color -> washed-white mobile vehicles.
			RwD3D9SetPixelShaderConstant(1, &fxParams, 1);
			pipeSetTexture(reflectionTex, 1);
			mobileVsOk = vehBindVS(mobileVehiclePipeVS, "mobileveh_vs");
			vehBindPS(mobileVehiclePipePS, "mobileveh_ps");
		}else{
			mobileVsOk = vehBindVS(vehiclePipeVS, "mobile_vehicle_vs");
			vehBindPS(simplePS, "mobile_vehicle_ps");
		}

		if(mobileVsOk)
			D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);
	}
	vehiclePipe_cleanup();
}

// ===========================================================================
// vehReceiptGate — bounded / on-change / periodic gate for the per-draw
// receipts below (LOGGING ONLY: never touches render state, shaders or draw
// behaviour).
// ---------------------------------------------------------------------------
// The receipts used per-DRAW counters (%300 draws, %3600 draws, "first 8 per
// 2 s window"), so their line count scaled with traffic instead of with time:
// one 10-minute run emitted 21,338 [VehiclePBR], 4,198 [VehLight], 1,920
// [WheelSpec], 424 [VehPaint], 236 [VehBlack] lines. The first fix keyed the
// budget on RWSRCGLOBAL(renderFrame) with 300/600-frame gaps intended as
// ~5 s/~10 s @60 fps — but in this build renderFrame advances ~3.5 kHz
// (~58 per display frame) and RESETS every ~65,400 (~18 s): the 300-frame
// change gap collapsed to ~86 ms, the 600-frame summary to ~170 ms, and each
// reset underflowed the unsigned gap and re-armed the gate. The 00:09 run
// still logged 28,190 [VehiclePBR] + 2,229 [WheelSpec] + 2,192 [VehLight] +
// 2,179 [VehBlack] lines in 285 s. The budget is WALL-CLOCK now (GetTickCount,
// unsigned subtraction is wrap-safe for the 49.7-day tick roll) and allows a
// receipt when:
//   * it is among the FIRST receipts of the process — run-start evidence,
//     at least the first 8 per receipt class, as before; else
//   * `changed` — the caller's tuple differs from the last LOGGED one AND
//     at least MIN_GAP_MS (5 s) passed — a change transition; else
//   * SUM_GAP_MS (60 s) passed — a periodic summary even when nothing changed.
// MIN_GAP < SUM_GAP, so where the signature changes every draw (traffic) the
// gate degrades to a plain ~5 s summary: never more than ~1 line per class
// per 5 s, never per draw. POD aggregate with a constant initializer: no
// dynamic init and no guard, per the /Zc:threadSafeInit- rule in skygfx.h.
// ===========================================================================
struct vehReceiptGate {
	enum { FIRST = 8, MIN_GAP_MS = 5000, SUM_GAP_MS = 60000 };
	unsigned int logged;	// receipts emitted so far (process lifetime)
	DWORD last;		// GetTickCount of the last emitted receipt

	// true = emit this receipt now (caller refreshes its signature after)
	bool armed(bool changed){
		const DWORD now = GetTickCount();
		if(logged < (unsigned int)FIRST){
			logged++;
			last = now;
			return true;
		}
		const DWORD gap = now - last;	// unsigned: wrap-safe
		if(gap >= (DWORD)SUM_GAP_MS || (changed && gap >= (DWORD)MIN_GAP_MS)){
			logged++;
			last = now;
			return true;
		}
		return false;
	}
};

// "Hot" = active debug diagnostics requested. Normal play (diagLevel>=1 and no
// postfxDumpDebug) skips noisy per-mesh receipt work after first-seen budget.
static inline bool vehDiagHotNow(void){
	return config && (config->postfxDumpDebug != 0 || config->diagLevel <= 0);
}

// ===========================================================================
// [WheelSpec] bounded receipt for wheel-atomic mesh draws.
// ---------------------------------------------------------------------------
// First 8 receipts of the process, then a change transition (path/tex/wheel
// contract changed and >= ~5 s since the last) or a forced 60 s summary —
// vehReceiptGate above; shared budget across every call site, so the rubber
// and opaque paths of the same wheel atomic are logged in receipt order.
// Read-only; the diffuse alpha stats come from the shared TAC classifier
// (bounded top-mip lock, cached per texture identity - TexAlpha_ClassifyEx).
//
// Why: a wheel that "has alpha" but is drawn as a full oval means the draw's
// alpha contract and the texture's alpha disagree. This line puts the four
// inputs of that decision side by side for one draw:
//   * TAC verdict + raw alpha counts (what the texture actually carries),
//   * the c22/c23 PBR tuple and the env/IBL binds (what the shading uses),
//   * the DEVICE blend / alpha-test state (what the rasteriser does).
// Judgement guide: TAC=FADED with blend=0 is the alpha-ignoring draw;
// TAC=CUTOUT with atest=0 (or func=ALWAYS) paints the holes; TAC=OPAQUE is
// the only case where diff.a may be ignored.
// ===========================================================================
static void
vehWheelSpecReceipt(const char *path, RwTexture *tex, const RwRGBAReal &matCol,
                    const RwRGBA &matColSrc, const float *c22, const float *c23,
                    const void *env, const void *ibl, int indoor,
                    const void *ps, const void *vs, int hasAlpha, int wheel)
{
	// vehReceiptGate: first 8 receipts, then on a path/tex/wheel contract
	// change after ~5 s, else a forced 60 s summary. The old logic was
	// "first 8 draws per 2 s window" — draw-rate keyed (1,920 lines/run).
	static vehReceiptGate s_gate = { 0, 0 };
	static const char *s_path = NULL;
	static RwTexture *s_tex = NULL;
	static int s_wheel = -1, s_indoor = -1, s_hasAlpha = -1;
	const RwUInt32 frame = RWSRCGLOBAL(renderFrame);
	const bool changed = (path != s_path || tex != s_tex || wheel != s_wheel
		|| indoor != s_indoor || hasAlpha != s_hasAlpha);
	if(!vehDiagHotNow() && s_gate.logged >= (unsigned int)vehReceiptGate::FIRST)
		return; // not hot: keep first-seen only
	if(!s_gate.armed(changed))
		return;
	const int draw = (int)(s_gate.logged - 1);	// 0-based receipt index
	s_path = path;
	s_tex = tex;
	s_wheel = wheel;
	s_indoor = indoor;
	s_hasAlpha = hasAlpha;

	int texW = 0, texH = 0, rasFmt = -1;
	int tac = TAC_UNKNOWN;
	TexAlphaResult ta;
	memset(&ta, 0, sizeof(ta));
	if(tex && tex->raster){
		texW = tex->raster->width;
		texH = tex->raster->height;
		rasFmt = (int)tex->raster->cFormat;
		tac = TexAlpha_ClassifyEx(tex, &ta);
	}
	int vtxA = 0;
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &vtxA);
	DWORD blend = 0, srcB = 0, dstB = 0, atEn = 0, aFn = 0, aRef = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &srcB);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &dstB);
		d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &atEn);
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &aFn);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &aRef);
	}
	dbglog("[WheelSpec] frame=%u draw=%d path=%s wheel=%d tex='%s' %dx%d rasFmt=%d d3dFmt=%d TAC=%s "
	       "aStat(n=%d z=%d p=%d) matCol=(%.3f,%.3f,%.3f) src=(%u,%u,%u,%u) "
	       "c22=(%.3f,%.3f,%.3f,%.3f) c23=(%.3f,%.3f,%.3f) env=%p ibl=%p indoor=%d layers=0x%X "
	       "PS=%p VS=%p hasA=%d | blend=%lu src=%lu dst=%lu atest=%lu func=%lu ref=%lu vtx=%d",
	       frame, draw, path, wheel, tex ? tex->name : "", texW, texH, rasFmt, (int)ta.fmt,
	       vehAlphaClassName(tac), ta.st.samples, ta.st.zero, ta.st.partial,
	       matCol.red, matCol.green, matCol.blue,
	       (unsigned)matColSrc.red, (unsigned)matColSrc.green,
	       (unsigned)matColSrc.blue, (unsigned)matColSrc.alpha,
	       c22[0], c22[1], c22[2], c22[3], c23[0], c23[1], c23[2],
	       env, ibl, indoor, config ? (unsigned)config->vehPBRLayers : 0u,
	       ps, vs, hasAlpha,
	       (unsigned long)blend, (unsigned long)srcB, (unsigned long)dstB,
	       (unsigned long)atEn, (unsigned long)aFn, (unsigned long)aRef, vtxA);
}

// ===========================================================================
// [CopPaint] bounded receipt for emergency-vehicle draws: every mesh of a cop
// model (IsVehicleCopByID) AND any texture name containing "copcarla"/"police"
// (so the non-cop-named chassis textures - vehiclegrunge256/generic/decals -
// that carry the two-tone trim are classified too). The LSPD cruiser colour
// report needs every source on one line, in the order the PS consumes them:
//   matCol - PS c19 (linear, post pow 2.2) AND the raw material bytes it came
//            from: black paint here is expected, a warm value is a source;
//   paint  - the paintTable row selected for this model (index + the row's own
//            values as VehShaders_GetPaintPBR returned them, BEFORE shininess
//            shaping / BRDF / chrome overrides mutate the working copy): a
//            wrong model index or hash row is visible as an out-of-family row;
//   env    - reflTint built from matCol, c3.x coverage, c1.w carcols shine,
//            c20.w mask gate;
//   ibl    - c20.x ambient weight and whether s3 was actually bound (c46.y);
//   sky    - c28 {skyTop rgb, skyReflect};
//   pbr    - the final c22/c23 tuple (post BRDF/chrome/shine shaping);
//   cls    - geometry flags (MODULATE bit), raw env-map shininess, the final
//            surfType label, frame-name chrome / threshold-chrome verdict and
//            chromeThreshold: names the material/decision class of every trim
//            draw so a pale patch maps back to ONE rule;
//   s1/s3  - bound dimensions and the LIVE sampler tuple at draw time (a
//            POINT member or a WRAP fold is visible here).
// Bounded twice: at most 16 lines per frame, and the budget re-arms only when
// the 2 s "CopPaint" throttle fires on a new frame.
// ===========================================================================
static bool
vehCopTexName(const char *texName)
{
	return texName && (strstri(texName, "copcarla") || strstri(texName, "police"));
}

static const char *
vehBrdfClassName(int surfType)
{
	switch(surfType){
	case SURFACE_CAR_BODY:    return "body";
	case SURFACE_CAR_CHROME:  return "chrome";
	case SURFACE_CAR_PLASTIC: return "plastic";
	case SURFACE_CAR_RUBBER:  return "rubber";
	case SURFACE_CAR_GLASS:   return "glass";
	case SURFACE_CAR_TIRE:    return "tire";
	case SURFACE_CAR_WHEEL:   return "wheel";
	case SURFACE_CAR_HEADLIGHT: return "headlight";
	case SURFACE_CAR_TAILLIGHT: return "taillight";
	case SURFACE_CAR_CARBON:  return "carbon";
	case SURFACE_CAR_LEATHER: return "leather";
	case SURFACE_CAR_FABRIC:  return "fabric";
	case SURFACE_CAR_DIRT:    return "dirt";
	case SURFACE_CAR_RUST:    return "rust";
	case SURFACE_CAR_MATTE:   return "matte";
	case SURFACE_CAR_CLEARCOAT: return "clearcoat";
	default:                  return "other";
	}
}

static void
vehCopPaintReceipt(const char *texName, int surfType,
                   const RwRGBAReal &matCol, const RwRGBA &matColSrc,
                   int paintType,
                   float rowSpec, float rowGloss,
                   float rowTintR, float rowTintG, float rowTintB,
                   float rowNoise, float rowEdge,
                   float envEff, float shine, int maskOn,
                   float iblWeight, int iblBound, const float *sky,
                   float c22Gloss, float c22Spec, float c22Tint, float c22Metal,
                   int wheel, float c23Noise, float c23Edge,
                   unsigned int flags, float rawShininess,
                   int frameChrome, int chromePromoted, float chromeThr)
{
	static unsigned int s_frame = 0xFFFFFFFFu;
	static int s_draw = 0;
	static bool s_arm = false;
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame != s_frame){
		s_frame = frame;
		s_draw = 0;
		s_arm = dbglog_throttle("CopPaint");
	}
	if(!s_arm || s_draw >= 16)
		return;
	const int draw = s_draw++;

	VehSamplerState s1, s3;
	vehSamplerGet(1, &s1);
	vehSamplerGet(3, &s3);
	int s1w = 0, s1h = 0, s3w = 0, s3h = 0;
	if(reflectionTex && reflectionTex->raster){
		s1w = reflectionTex->raster->width;
		s1h = reflectionTex->raster->height;
	}
	extern IDirect3DTexture9 *g_iblTex;
	if(g_iblTex){
		D3DSURFACE_DESC desc;
		if(SUCCEEDED(g_iblTex->GetLevelDesc(0, &desc))){
			s3w = (int)desc.Width;
			s3h = (int)desc.Height;
		}
	}
	// reflTint the PS builds for the env sample: lerp(white, matCol,
	// 0.5*(1-metallicness)) - printed so the receipt shows the tint that
	// actually multiplies the env, not just its inputs.
	const float tintMix = 0.5f * (1.0f - c22Metal);
	const float tintR = 1.0f + (matCol.red   - 1.0f) * tintMix;
	const float tintG = 1.0f + (matCol.green - 1.0f) * tintMix;
	const float tintB = 1.0f + (matCol.blue  - 1.0f) * tintMix;

	dbglog("[CopPaint] frame=%u draw=%d tex='%s' surf=%d(%s) "
	       "cls(flags=0x%X mod=%d rawShine=%.3f frameChrome=%d promo=%d thr=%.3f) "
	       "matCol=(%.3f,%.3f,%.3f) src=(%u,%u,%u,%u) "
	       "paint[row=%d spec=%.2f gloss=%.2f tint=(%.2f,%.2f,%.2f) noise=%.2f edge=%.2f] "
	       "env=(tint=%.2f,%.2f,%.2f eff=%.2f shine=%.2f mask=%d) "
	       "ibl=(w=%.2f bound=%d) sky=(%.2f,%.2f,%.2f str=%.2f) "
	       "c22=(%.3f,%.3f,%.3f,%.3f) c23=(%d,%.3f,%.3f) "
	       "s1=%dx%d[f=%lu/%lu/%lu a=%lu/%lu] s3=%dx%d[f=%lu/%lu/%lu a=%lu/%lu]",
	       frame, draw, texName ? texName : "", surfType, vehBrdfClassName(surfType),
	       flags, !!(flags & rpGEOMETRYMODULATEMATERIALCOLOR) ? 1 : 0,
	       rawShininess, frameChrome, chromePromoted, chromeThr,
	       matCol.red, matCol.green, matCol.blue,
	       (unsigned)matColSrc.red, (unsigned)matColSrc.green,
	       (unsigned)matColSrc.blue, (unsigned)matColSrc.alpha,
	       paintType, rowSpec, rowGloss, rowTintR, rowTintG, rowTintB, rowNoise, rowEdge,
	       tintR, tintG, tintB, envEff, shine, maskOn,
	       iblWeight, iblBound,
	       sky[0], sky[1], sky[2], sky[3],
	       c22Gloss, c22Spec, c22Tint, c22Metal, wheel, c23Noise, c23Edge,
	       s1w, s1h, (unsigned long)s1.min, (unsigned long)s1.mag, (unsigned long)s1.mip,
	       (unsigned long)s1.addrU, (unsigned long)s1.addrV,
	       s3w, s3h, (unsigned long)s3.min, (unsigned long)s3.mag, (unsigned long)s3.mip,
	       (unsigned long)s3.addrU, (unsigned long)s3.addrV);
}

// ===========================================================================
// [CopTrim] bounded receipt (first 8 draws per process): names the unpainted
// trim class proven from the shipped assets (docs/reports/cop-vs-taxi.md):
// copcarla/taxi chassis, doors and bumpers carry the trim (wheel arches,
// pillars, bezels, bumper trim) on white (no carcols paint marker) materials
// over vehiclegeneric256 - W:generic[ENS]/[ES]. Vanilla draws those as the
// literal white material colour * texture with only the material's own env
// shininess (rawShine 0..0.086), while the PBR body path used to give them
// the body paint row + envEff=1.0 + IBL sky (the pale cyan/cream patches).
// One line per draw, capped for the whole process so it can never flood; log
// lists the texture, frame node, model, geometry flags, raw/linear material
// colour, material surfaceProps, env/spec plugin state + raw env shininess,
// final env/IBL/sky config and the c22 tuple actually uploaded after the fix.
// ===========================================================================
static void
vehCopTrimReceipt(const char *texName, const char *nodeName, int modelIndex,
                  unsigned int flags, const RwRGBA &rawCol,
                  const RwRGBAReal &matCol, const RwSurfaceProperties &surf,
                  int origSurf, int finalSurf, int paintMarker,
                  int hasEnv1, int hasEnv2, int hasSpec, float rawShine,
                  float envEff, float shine, float iblW, int iblBound,
                  const float *sky, float c22Gloss, float c22Spec,
                  float c22Tint, float c22Metal)
{
	static int s_lines = 0;
	if(s_lines >= 8)
		return;
	s_lines++;
	dbglog("[CopTrim] frame=%u draw=%d tex='%s' node='%s' model=%d flags=0x%X "
	       "raw=(%u,%u,%u,%u) matCol=(%.3f,%.3f,%.3f) "
	       "surfProps(amb=%.2f diff=%.2f spec=%.2f) "
	       "plugin(env1=%d env2=%d spec=%d rawShine=%.3f) marker=%d "
	       "surf=%d->%d(%s) envEff=%.2f shine=%.2f ibl(w=%.2f bound=%d) "
	       "sky=(%.2f,%.2f,%.2f str=%.2f) c22=(%.3f,%.3f,%.3f,%.3f)",
	       (unsigned int)RWSRCGLOBAL(renderFrame), s_lines - 1,
	       texName ? texName : "", nodeName ? nodeName : "", modelIndex,
	       flags, (unsigned)rawCol.red, (unsigned)rawCol.green,
	       (unsigned)rawCol.blue, (unsigned)rawCol.alpha,
	       matCol.red, matCol.green, matCol.blue,
	       surf.ambient, surf.diffuse, surf.specular,
	       hasEnv1, hasEnv2, hasSpec, rawShine, paintMarker,
	       origSurf, finalSurf, vehBrdfClassName(finalSurf),
	       envEff, shine, iblW, iblBound,
	       sky[0], sky[1], sky[2], sky[3],
	       c22Gloss, c22Spec, c22Tint, c22Metal);
}

// Quarter-res depth prepass for one vehicle mesh (depthPrepass.cpp owns the
// target, state save/restore and the SSAO depth alias). Same gate as
// buildingPipe.cpp's site:
//   * depthPrepassEnable (default off -> this function is a no-op),
//   * the PBR vertex shader is the one bound (main_vehiclePBR writes
//     WorldPos : TEXCOORD2, which DepthPrepass.hlsl reads, and WVP is
//     already in VS c0-c3 for the atomic),
//   * main camera only: this callback also runs for the reflection pass
//     (gRenderingSpheremap) and for cameras other than Scene.camera.
// The depth PS is bound raw (behind the VehBindDedupe cache), so the caller's
// mesh PS is force-rebound right after the prepass draw - the same re-sync
// the PipeChain classify draw does at its vehDedupeForcePS call.
// Blended meshes are skipped by the call sites (a translucent pane is not an
// opaque receiver); cutout meshes are included as solid quads, exactly like
// the building path (QuarterDepth_Begin forces alpha test off).
static void vehDepthPrepass(RxD3D9ResEntryHeader *resEntryHeader,
                            RxD3D9InstanceData *instancedData,
                            VehBindDedupe *dedupe, void *meshPS)
{
	// F1 (perf-verify): the old gate used heightFogEnable, which the live
	// consumer dropped when the prepass was decoupled from fog. Mirror the
	// current consumer gate (depthPrepass.cpp QuarterDepth_ConfigOn) so this
	// helper can never disagree with it if it is ever re-wired:
	// depthPrepassEnable || ssaoEnable || smaaEnable || velocityBufferEnable.
	if(!config || !(config->depthPrepassEnable || config->ssaoEnable
	    || config->smaaEnable || config->velocityBufferEnable) || !vehiclePBRVS || !meshPS)
		return;
	if(gRenderingSpheremap)
		return;
	if(!Scene.camera || (RwCamera*)RWSRCGLOBAL(curCamera) != Scene.camera)
		return;
	void *depthPS = QuarterDepth_GetPS();
	if(depthPS && QuarterDepth_Begin()){
		vehBindPS(depthPS, "depthprepass_ps");
		D3D9Render(resEntryHeader, instancedData);
		vehDedupeForcePS(dedupe, meshPS);
	}
	QuarterDepth_End();
}

// ===========================================================================
// [VehBodyAlpha] bounded receipt - the first 16 opaque/body draws of the run.
//
// One line per body material decision:
//   class   - the alpha class the body path selected: opaque | cutout |
//             faded | marker | translucent | unknown | demoted | skip
//   matA    - the raw material color.alpha byte (vanilla's only alpha input)
//   hasAlpha- vanilla's vertex-alpha enable gate: vertexAlpha || matA != 255
//   tac     - the measured texture-alpha class (OPAQUE/CUTOUT/FADED/UNKNOWN)
//   blend   - the final D3DRS_ALPHABLENDENABLE this draw executes with
//   atest/af/aref - the alpha-test bundle the draw executes with (RW driver
//             cache = what the next flush applies, same source as
//             vehiclePipe_saveRenderState)
//   tex     - the diffuse texture name
//   verdict - the rule/outcome that chose the state: tac-opaque |
//             tac-cutout | tac-faded-blend | marker-opaque | mat-blend |
//             unknown-opaque | demoted-blend | demoted-opaque
// Bounded statically at 16 lines for the whole process, so it can never flood
// the log. Vanilla reference: CustomCarEnvMapPipeline.cpp:433.
// ===========================================================================
static void
vehBodyAlphaReceipt(const char *cls, int matA, int hasAlpha, int tac,
                    int blend, const char *texName, const char *verdict)
{
	enum { VEH_BODY_ALPHA_MAX = 16 };
	static int s_lines = 0;
	if(s_lines >= VEH_BODY_ALPHA_MAX)
		return;
	s_lines++;
	DWORD atest = 0, af = 0, aref = 0;
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &atest);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &af);
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &aref);
	dbglog("[VehBodyAlpha] class=%s matA=%d hasAlpha=%d tac=%s blend=%d "
	       "atest=%lu af=%lu aref=%lu tex='%s' verdict=%s",
	       cls, matA, hasAlpha, vehAlphaClassName(tac), blend,
	       (unsigned long)atest, (unsigned long)af, (unsigned long)aref,
	       texName ? texName : "", verdict);
}

// ===========================================================================
// c22/c23 branch-boundary invalidate (Glass_Vehicle vs VehiclePBR_Modern).
// ---------------------------------------------------------------------------
// PS c22/c23 are shared device registers with TWO vehicle contracts:
//   Glass_Vehicle       c22 = glassParams {tint rgb, opacity | LIGHT draws:
//                                cover roughness in .w — alpha forced 1.0,
//                                opacity unread on the light branch}
//                       c23 = lightParams {isLight, lightBoost,
//                                LENS-SPEC strength (was tintStrength, hard-0
//                                on light draws), 0}; glass draws keep
//                                c23.z = gtStr * glassFresnel
//   VehiclePBR_Modern   main(): c22 = pbrParams {gloss, spec, specTint, metal}
//                               c23 = paintNoise {wheel, noiseScale, edgeBlend, 0}
//                       main_rubber(): c22 = tireParams {roughness, F0, tintR, tintG}
//                                      c23 = tireParams2 {tintB, dirt, wear, 0}
// `vehDedupe` is LOCAL to one callback invocation (fresh per atomic), so the
// first mesh always uploads. Within a callback, vehDedupePBR skips only on a
// byte-identical 7-float tuple; that is safe only while the cached tuple
// belongs to the shader family that is about to draw. Invalidating on every
// family transition makes the entering draw (glass/light after paint, paint
// after glass, rubber after either) ALWAYS re-upload its own tuple, so a
// glass/light draw can never inherit a PBR paint tuple (and vice versa).
// vehDedupePBR/pipeUploadPBR remains the ONLY writer of c22/c23.
// Returns true when an already-uploaded family was invalidated.
// ===========================================================================
enum {
	VEH_CONST_FAMILY_NONE = 0,
	VEH_CONST_FAMILY_GLASS = 1,	// Glass_Vehicle (glass + light meshes)
	VEH_CONST_FAMILY_RUBBER = 2,	// Rubber_Vehicle_Modern (main_rubber)
	VEH_CONST_FAMILY_PBR = 3	// VehiclePBR_Modern main()
};
static bool
vehPBRConstFamilyEnter(VehBindDedupe *d, int *curFamily, int newFamily)
{
	if(*curFamily == newFamily)
		return false;
	const bool forced = (*curFamily != VEH_CONST_FAMILY_NONE);
	d->pbrValid = false;	// force the next vehDedupePBR to upload
	*curFamily = newFamily;
	return forced;
}

void
CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	if(!repEntry || !object)
		return;
	// legacyFaithful (V13/V14 defense): the master dispatch routes every
	// vehicle draw to the game's own PC callback (0x5D9900). If this custom
	// callback is ever reached directly, fall through to the vanilla callback
	// so the glass/lens heuristic routing (vehClassifyMesh below) and the
	// custom PBR/Modern path never run.
	if(vehLegacyFaithful()){
		CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe(repEntry, object, type, flags);
		return;
	}
	if(!config)
		return;
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpAtomic *atomic;
	RwInt32	numMeshes;
	RwBool noFx;
	CustomEnvMapPipeMaterialData *envData;
	CustomSpecMapPipeMaterialData *specData;
	RpMaterial *material;
	RwUInt32 materialFlags;
	RwBool hasEnv1, hasEnv2, hasSpec, hasAlpha;
	struct {
		float fresnel;
		float power;
		float lightmult;
		float shininess;
	} fxParams;
	// C1 FIX: member order must match the VS contract at c20 — canonical
	// write-up at the top of this file ("c20 SURFPROPS CONTRACT"): every
	// sibling upload writes {x:ambient, y:spec, z:diffuse, w:prelit}
	// (setupMaterial writes [0]/[2]/[3]; vehiclePipeVS reads surfDiff = .z).
	// The old {ambient, diffuse, specular, prelight} order put diffuse at y
	// and specular (usually 0) at z → VS directional loop multiplied by spec
	// → dark/wrong vehicles. Fills below assign by member name, so they land
	// in the correct slots after this reorder.
	struct {
		float ambient;
		float specular;
		float diffuse;
		float prelight;
	} surfProps;
	RwV3d eye;
	RwMatrix lightmat;
	float transform[16];
	memset(&fxParams, 0, sizeof(fxParams));
	memset(&surfProps, 0, sizeof(surfProps));

	atomic = (RpAtomic*)object;
	if(!atomic) return;

	RwFrame *atomicFrame = RpAtomicGetFrame(atomic);
	if(!atomicFrame){
		static int logOnce = 0;
		if(!logOnce){ dbglog("ENV_CB: NULL frame for atomic %p, skipping", atomic); logOnce++; }
		return;
	}
	// Vanilla routes any atomic whose frame node name starts "windscreen"
	// (case-insensitive) to the glass/alpha path even at material alpha 255
	// (VehicleModelInfo.cpp:948-972); pass the name to vehClassifyMesh.
	const char *nodeName = GetFrameNodeName(atomicFrame);

	_rwD3D9EnableClippingIfNeeded(object, type);

	// Render the IBL cubemap once per frame if no PBR building cb claimed
	// it first: this Env cb is the only OTHER g_iblTex consumer (s3 binds at
	// the opaque path ~:2145 and the rubber path ~:1925), and with
	// buildingPipe != PBR nothing else renders it → s3 never binds → black
	// vehicle IBL ("combo C"). Shared frame stamp in pipeEnsureIBLBuffer
	// makes this idempotent against the PBR building cb's call.
	// Skipped under gRenderingSpheremap: this cb also runs inside the
	// sphere-map pass (see the s1 feedback guards below), where a main-
	// camera Im2D pass must not execute. The stamp is NOT consumed on the
	// skipped path, so the first normal invocation later in the frame still
	// renders it.
	// Cull snapshot BEFORE the IBL pass below: the entry value is the
	// entity's own decision (CULLNONE survives for DISABLE_BACKFACE_CULLING
	// models and the boat alpha atomics - see pipeEnterCullMode).
	RwUInt32 vehCull = rwCULLMODECULLBACK;
	RwRenderStateGet(rwRENDERSTATECULLMODE, &vehCull);
	if(vehCull != rwCULLMODECULLNONE && vehCull != rwCULLMODECULLBACK)
		vehCull = rwCULLMODECULLBACK;
	if(!gRenderingSpheremap)
		pipeEnsureIBLBuffer();

	// Re-assert the pipe cull — mirror of buildingPipe.cpp:731. This cb
	// runs pipeEnsureIBLBuffer above (fullscreen Im2D pass:
	// ImmediateModeRenderStatesSet parks rw cull at NONE and the pass's
	// raw D3DRS_CULLMODE writes bypass the rw cache), then keeps drawing
	// vehicle geometry. If the caches still say BACK while the device
	// kept the pass's leftover value, a plain rw set no-ops (double
	// no-op) and vehicles render double-sided / wrongly culled. Force all
	// three cull layers back to the ENTRY value (vehCull) through
	// pipeForceCullMode - the old literal CULLBACK overrode a deliberate
	// CULLNONE.
	pipeForceCullMode(vehCull);

	// ...and re-assert the ALPHA block for the same reason. The
	// pipeEnsureIBLBuffer() Im2D pass above restores the raw alpha/blend
	// states from a device-side snapshot (postfx.cpp Save/RestoreRawGeom
	// States) which can disagree with the driver cache, and the Switch's
	// pipeForceAlphaBlock ran BEFORE it — mirror of buildingPipe.cpp:961,
	// which exists for exactly this ordering. Without it this cb keeps
	// drawing vehicles with whatever alpha-test/ref/blend the pass left:
	// alpha-test off at the device -> cutout shells and glass show their
	// transparent texels, ref off-by-a-domain -> grey posterized blobs.
	pipeForceAlphaBlock();

	// Per-frame debug logging — now behind vehReceiptGate (see :1781):
	// first 8 banner events, then only when the shader/env binding changed
	// after ~5 s, else a forced 60 s summary. The old
	// `vehLogCounter++ % 3600` counted cb (per-draw) invocations, i.e. it was
	// draw-rate keyed, and both this banner AND the MESH@frame block in the
	// mesh loop armed off it — the bulk of the 21,338 [VehiclePBR] lines/run.
	static vehReceiptGate s_bannerGate = { 0, 0 };
	static void *s_bannerVS = NULL;
	static void *s_bannerPS = NULL;
	static RwTexture *s_bannerRef = NULL;
	static RwRaster *s_bannerEnv = NULL;
	const bool vehLogChanged = (vehiclePBRVS != s_bannerVS
		|| VehiclePBR_Modern != s_bannerPS
		|| reflectionTex != s_bannerRef || envFB != s_bannerEnv);
	bool vehLogThisFrame = s_bannerGate.armed(vehLogChanged);

	if(vehLogThisFrame){
		s_bannerVS = vehiclePBRVS;
		s_bannerPS = VehiclePBR_Modern;
		s_bannerRef = reflectionTex;
		s_bannerEnv = envFB;
		RwUInt32 frame = RWSRCGLOBAL(renderFrame);
		dbglog("[VehiclePBR] === FRAME %u ===", frame);
		dbglog("[VehiclePBR] atomic=%p flags=%X", atomic, flags);
		dbglog("[VehiclePBR] shaders: VS=%p PS=%p", vehiclePBRVS, VehiclePBR_Modern);
		dbglog("[VehiclePBR] iCanHasNeoCar=%d iCanHasbuildingPipe=%d", iCanHasNeoCar, iCanHasbuildingPipe);
		// Env map texture diagnostics
		extern RwTexture *reflectionTex;
		extern RwRaster *envFB;
		if(reflectionTex){
			RwRaster *r = RwTextureGetRaster(reflectionTex);
			dbglog("[VehiclePBR] refTex=%p raster=%p %dx%d", reflectionTex, r, r ? r->width : 0, r ? r->height : 0);
		}else{
			dbglog("[VehiclePBR] refTex=NULL");
		}
		dbglog("[VehiclePBR] envFB=%p %dx%d", envFB, envFB ? envFB->width : 0, envFB ? envFB->height : 0);
	}

	float colorscale = 1.0f;
	RwD3D9SetPixelShaderConstant(0, &colorscale, 1);

	pipeGetComposedTransformMatrix(atomic, transform);
	vehSanitizeMatrix16(transform);
	RwD3D9SetVertexShaderConstant(0, transform, 4);
	pipeGetWorldMatrix(transform);
	vehSanitizeMatrix16(transform);
	RwD3D9SetVertexShaderConstant(30, transform, 4);

	RwCamera *curCam = (RwCamera*)RWSRCGLOBAL(curCamera);
	if(curCam){
		RwFrame *camFrame = RwCameraGetFrame(curCam);
		if(camFrame){
			RwMatrix *camLTM = RwFrameGetLTM(camFrame);
			if(camLTM) eye = camLTM->pos;
			else eye = {0,0,0};
		} else eye = {0,0,0};
	} else eye = {0,0,0};
	eye.x = vehFiniteOr0(eye.x);
	eye.y = vehFiniteOr0(eye.y);
	eye.z = vehFiniteOr0(eye.z);
	// Frame-constant cache key: camera-dependent blocks below (eye, view
	// rotation) are keyed on the live camera, light blocks on their sources.
	unsigned int pbrFrame = RWSRCGLOBAL(renderFrame);
	const void *pbrCamera = (const void*)RWSRCGLOBAL(curCamera);
	{
		float eyeV[3] = { eye.x, eye.y, eye.z };
		if(!pbrConstReuse(PBRC_EYE_VS, pbrFrame, pbrCamera, 0, eyeV, 3))
			RwD3D9SetVertexShaderConstant(34, &eye, 1);
	}
	// PS c2 is NOT cached: the same register is written with fog/water values
	// by other callbacks, so a skipped upload could keep the wrong value.
	RwD3D9SetPixelShaderConstant(2, &eye, 1);
	// PS c25-c27 = view rotation for SphereEnvMapUV. Opaque main() uploads
	// these per-mesh, but Glass_Vehicle also reads them and the glass path
	// never set them — with Building=PBR first in the frame they hold
	// stale/zero values from the building pass, so glass env UVs collapse
	// and the window quads wash white (ghost-car look). Upload once here
	// for every Env-cb mesh path.
	{
		D3DMATRIX viewMat;
		RwD3D9GetTransform(D3DTS_VIEW, &viewMat);
		float viewRot[12] = {
		viewMat._11, viewMat._21, viewMat._31, 0.0f,
		viewMat._12, viewMat._22, viewMat._32, 0.0f,
		viewMat._13, viewMat._23, viewMat._33, 0.0f };
		// Non-finite view rotation -> zero fallback (defined, no NaN).
		vehSanitizeFloats(viewRot, 12, 0.0f);
		// Sole writer of PS c25-c27 in the whole project (grep), and the
		// view matrix only changes per camera/frame -> cache per camera.
		if(!pbrConstReuse(PBRC_VIEWROT_PS, pbrFrame, pbrCamera, 0, viewRot, 12))
			RwD3D9SetPixelShaderConstant(25, viewRot, 3);
	}
	RwMatrix *pbrLTM = RwFrameGetLTM(atomicFrame);
	if(!pbrLTM || RwMatrixInvert(&lightmat, pbrLTM) == NULL){
		RwMatrixSetIdentity(&lightmat);
		if(dbglog_throttle("inv_lightmat_pbr"))
			dbglog("[VEHICLE] PBR: %s -> identity light matrix",
				pbrLTM ? "singular atomic LTM" : "atomic LTM NULL");
	}
	if(flags & rpGEOMETRYLIGHT)
		uploadLights(&lightmat);
	else{
		// No rpGEOMETRYLIGHT: ambient is still required by the PBR VS/PS (c4/c24).
		// uploadNoLights() zeroed ambient and produced near-black meshes (same
		// class as the IV old-callback fix in the IV body branch). Sun stays
		// gated by rpLIGHTLIGHTATOMICS inside uploadLights() (vanilla-correct),
		// so this does not force sun on, it only prevents a black ambient.
		uploadLights(&lightmat);
		if(dbglog_throttle("veh_nolight_ambient"))
			dbglog("[VehLights] no-GEOMETRYLIGHT atomic: kept ambient+gated sun (avoided zero ambient)");
	}

	//CVector *sunPos = (CVector*)(*(DWORD*)0xB79FD0 * 12 + 0xB7CA50);
	//RwD3D9SetPixelShaderConstant(3, &sunPos, 1);

	resEntryHeader = (RxD3D9ResEntryHeader *)(repEntry + 1);
	instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);
	if(resEntryHeader->indexBuffer != NULL)
		RwD3D9SetIndices(resEntryHeader->indexBuffer);
	_rwD3D9SetStreams(resEntryHeader->vertexStream,resEntryHeader->useOffsets);
	RwD3D9SetVertexDeclaration(resEntryHeader->vertexDeclaration);
	numMeshes = resEntryHeader->numMeshes;

	int alphafunc;
	int src, dst;
	int fog;
	int textureaddress;
	RwBool zwrite;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphafunc);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &src);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &dst);
	RwRenderStateGet(rwRENDERSTATEFOGCOLOR, &fog);
	// Glass/light path forces WRAP + ZWRITE off and used to hand back
	// hard-coded CLAMP/TRUE; keep the entry values instead.
	RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS, &textureaddress);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &zwrite);
	// Alpha-test bundle handed back after the glass/light draw (parity delta
	// #4): the reference restores the entry enable + function ref instead of
	// leaving the glass-path forces behind. ALPHATESTENABLE has no rw render
	// state, so it is snapshotted from the RW driver cache (L2) - same layer
	// and same reason as vehiclePipe_saveRenderState. The ref has an rw-side
	// value (L1) plus the D3DRS_ALPHAREF mirror (L2/L3) restored below.
	DWORD alphatestenable = TRUE;
	int alphatestref = 0;
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &alphatestenable);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alphatestref);
	// ALPHABLENDENABLE / BLENDOP are forced per mesh below (opaque blend
	// decision at the paint path, additive block on the glass/light path) and
	// no path restores both of them at the exit; snapshot the L2 values - same
	// layer and same reason as ALPHATESTENABLE above - so the exit can hand
	// them back exactly.
	DWORD alphablendenable = FALSE;
	DWORD blendop = (DWORD)D3DBLENDOP_ADD;
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &alphablendenable);
	RwD3D9GetRenderState(D3DRS_BLENDOP, &blendop);
	// Stage-1 (env) / stage-2 (mask) / stage-3 (IBL) sampler tuples handed back
	// at exit: the s1 env binds, the s2 mask bind and s3 IBL binds below force
	// LINEAR min/mag/mip through vehForceEnvSampler, and a POINT entry is
	// exactly what turns a small mipmapped source into a block grid. Same
	// discipline as the sampU/sampV snapshot in vehiclePipe_saveRenderState.
	// Pre-seeded so a failed Get can never make the restore write garbage.
	VehSamplerState envS1Entry, maskS2Entry, iblS3Entry;
	vehSamplerGet(1, &envS1Entry);
	vehSamplerGet(2, &maskS2Entry);
	vehSamplerGet(3, &iblS3Entry);

	noFx = CVisibilityPlugins__GetAtomicId(atomic) & 0x6000 || !(flags & rpGEOMETRYLIGHT);
	// Reflection profile resolved ONCE per draw (water-profile pattern); every
	// env/reflection upload below reads this copy instead of config/literals.
	const ReflectionProfile refl = ResolveReflectionProfile();
	// ONE vehicle resolver (docs/reports/vehicle-unification.md): title style
	// preset + sliders -> per-draw param block. MODERN (default) is the
	// identity row (every gain 1.0, layers = config->vehPBRLayers), so every
	// consumer below is bit-identical at the shipped defaults; ps2/xbox/vc/
	// sa_classic apply the documented preset deltas. legacyFaithful never
	// reaches this callback (the head forwards to the game's own callback).
	VehParams vp;
	Veh_ResolveParams(vp);
	// envFresnel is NOT uploaded on this path: VehiclePBR_Modern main() never
	// reads c1.x, and no PS bound here (main/Glass_Vehicle/main_rubber) reads
	// COLOR1 (the VS c21.x rim), so the value had no consumer. The legacy Env
	// cb (envCarVS/envCarPS) still uploads it below.
	fxParams.power = vehFiniteOr0(refl.envPower);
	fxParams.lightmult = CCustomCarEnvMapPipeline__m_EnvMapLightingMult;

	// Part A3 + Part B — PS c44 = {chromeClearcoat, envSpecularityMult, 0, 0}.
	// Single upload site for the whole Env cb (before the mesh loop, same
	// region as fxParams init) — D3D9 PS constants are device-global, so this
	// must be re-uploaded every cb invocation (mobileBuildingVS uses c44 as VS
	// campos, but c44 is untouched in any PS — safe). Separate register from
	// the fix-10 c22/c23 single-upload site (pipeUploadPBR), so no conflict.
	{
		// REFLECTION REGISTER CONTRACT (see VehiclePBR_Modern.hlsl c44 note):
		//   x chromeClearcoat, y envSpecularityMult — unchanged
		//   z vehEnvStrengthMode (0/1): intensity -> Fresnel coverage instead
		//     of env content (energy-consistent; identical at intensity 1.0)
		//   w vehEnvGlint (0..1): standalone Mobile-style sun glint, 0 = off
		float chromeParams[4] = {
			refl.chromeClearcoat * vp.clearcoatGain,	// c44.x (*1.0 = identity on modern)
			refl.envSpecularityMult * vp.specGain,		// c44.y (*1.0 = identity on modern)
			refl.strengthMode,
			refl.envGlint
		};
		RwD3D9SetPixelShaderConstant(44, chromeParams, 1);
	}
	// Mask term is CPU-gated on the TXD actually loading (see the c20.w upload
	// below) — say so once instead of silently losing the PS2/Specular/Neo
	// mask parity this toggle is supposed to restore. Bounded by
	// vehReceiptGate (first 8, then 60 s summary): the old 2 s
	// dbglog_throttle re-printed it for the whole run while the TXD was
	// missing.
	if(refl.envMask > 0.0f && !CarPipe::reflectionMask){
		static vehReceiptGate s_maskGate = { 0, 0 };
		if(s_maskGate.armed(false))
			dbglog("[VehiclePBR] vehEnvMask=1 but CarReflectionMask is NULL — mask term off");
	}

	// VS c28.x = vehPrelightFallback — the non-prelit lit-colour floor the
	// main_vehiclePBR VS applies (see the branch at vehiclePipeVS.hlsl and
	// the config note in skygfx.h). Uploaded once per cb, BEFORE the mesh
	// loop, so every path that binds vehiclePBRVS (opaque paint, glass, the
	// rubber/tire branch) reads the same value; D3D9 VS constants are
	// device-global, so it must be re-sent on every cb invocation.
	{
		float litFallback[4] = { vehFiniteOr0(config->vehPrelightFallback), 0.0f, 0.0f, 0.0f };
		RwD3D9SetVertexShaderConstant(28, litFallback, 1);
	}

	surfProps.prelight = flags & rpGEOMETRYPRELIT ? 1.0f : 0.0f;

	// Per pixel lights: frame-constant (world-space sun + extra directionals,
	// no mesh/material input) -> cached per frame. The same block is re-sent
	// inside the mesh loop below; that copy now hits this cache.
	{
		float fp[16];
		int fn = pbrLightFingerprint(fp);
		// Only cache when there are no extra directionals: with extras the
		// building PBR cb zeroes c6-c18 while this cb fills them, so a cache
		// hit after the building pass could keep the wrong set. The extras
		// path also invalidates the entry, or a later no-extras call in the
		// same frame would reuse a key that no longer matches the registers.
		bool reuse = false;
		if(NumExtraDirLightsInWorld == 0)
			reuse = pbrConstReuse(PBRC_LIGHTS_PS, pbrFrame, pDirect, NumExtraDirLightsInWorld, fp, fn);
		else
			s_pbrConstCache[PBRC_LIGHTS_PS].valid = false;
		if(!reuse){
			// legacyFaithful (V2): respect rpLIGHTLIGHTATOMICS - the Force
			// variant ignores it; the gated PS upload yields the same value
			// when the flag is set and black when it is not.
			if(vehLegacyFaithful())
				pipeUploadLightColorPS(pDirect, REG_directCol);
			else
				pipeUploadLightColorForcePS(pDirect, REG_directCol);
			pipeUploadLightDirectionForcePS(pDirect, REG_directDir);
			for(int i = 0; i < 6; i++){
				// Array entries can be NULL (same guard as neo_render.cpp:170);
				// RpLightGetType dereferences the light.
				RpLight *extra = pExtraDirectionals ? pExtraDirectionals[i] : NULL;
				if(i < NumExtraDirLightsInWorld && extra && RpLightGetType(extra) == rpLIGHTDIRECTIONAL){
					pipeUploadLightColorPS(extra, REG_directCol+i+1);
					pipeUploadLightDirectionPS(extra, REG_directDir+i+1);
				}else{
					pipeUploadZeroPS(REG_directCol+i+1);
					pipeUploadZeroPS(REG_directDir+i+1);
				}
			}
		}
	}
	pbrConstLog("VehEnvPBR");

	// Per-atomic guard for the frame-constant uploads that used to repeat for
	// every mesh inside the loop (screen size, ambient, IBL weights, sky).
	bool opaqueConstsDone = false;
	// F1 (perf-verify): glass/light (:3246) and rubber (:3537) meshes write
	// their OWN PS c46/c28 values mid-loop, clobbering the hoisted per-atomic
	// opaque values. Without this flag the next opaque mesh would skip the
	// re-upload and draw with c46.x=0 (every PBR layer disabled) and/or a
	// zeroed sky c28. Set by those clobbering writers; consumed (cleared)
	// when the opaque path re-asserts the per-atomic values below.
	bool sharedConstsClobbered = false;
	// c28 mirror for the [VehPaint] receipt below: the sky upload happens once
	// per atomic, the receipt runs per mesh.
	float skyPaint[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

	// TRANSIENT-camRas parity with buildingPipe.cpp (same fix, same reason):
	// while the env capture runs, Scene.camera's raster is the env target,
	// not the screen, so the c29 screen-size basis must not be fed to the
	// vehicle shader from that window.
	extern bool GetScreenSize(int *w, int *h);
	int scrW = 0, scrH = 0;
	bool screenKnown = GetScreenSize(&scrW, &scrH);
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL; // NULL camera → 0x7FAD4D-class fault

	// Indoors (garage/tunnel/interior) the dynamic-sky capture on s3 is not
	// the environment the player sees. The ref lineage binds an indoor-neutral
	// texture and zeroes the IBL ambient weight (c20.x). This tree has no
	// neutral texture, so the minimal inline equivalent is: gate the IBL
	// terms off via c46.y=0, zero c20.x, and leave s3 unbound indoors (D3D9
	// samples an unbound stage as zero, which the PS guards treat as
	// "no IBL content" - the same effect as a black neutral texture).
	extern int* CGame__currArea;
	bool isIndoor = CGame__currArea && *CGame__currArea != 0;

	// PERF2: per-callback dedupe of repeated binds/uploads across the meshes
	// of this atomic (see VehBindDedupe above).
	VehBindDedupe vehDedupe;
	vehDedupeInit(&vehDedupe);
	// Which shader family currently owns the uploaded c22/c23 tuple (see
	// vehPBRConstFamilyEnter). 0 until the first mesh of this callback uploads.
	int vehConstFamily = VEH_CONST_FAMILY_NONE;
	// s6 env-cube sampler/texture cache (per-atomic). Uniform when bound.
	IDirect3DCubeTexture9 *vehLastEnvCube = NULL;
	bool vehS6SamplerSet = false;
	// Cached diag-hot flag: when false, skip noisy per-mesh receipt work but
	// keep first-seen/error receipts visible (vehReceiptGate FIRST phase).
	const bool vehDiagHot = (config && (config->postfxDumpDebug != 0 || config->diagLevel <= 0));

	// Quarter-res depth prepass: one bracket per atomic (plan #2).
	// Batched before the main mesh loop so RT/DS/VP/state/PS save-restore
	// happens once per atomic instead of per mesh. Eligibility mirrors the
	// former per-mesh gates: PBR VS, main camera, not spheremap, and only
	// opaque/rubber (non-blended, non-glass/light) meshes.
	if(vehiclePBRVS && VehiclePBR_Modern && !gRenderingSpheremap
	   && Scene.camera && (RwCamera*)RWSRCGLOBAL(curCamera) == Scene.camera){
		void *depthPS = QuarterDepth_GetPS();
		if(depthPS && QuarterDepth_Begin()){
			RwD3D9SetVertexShader(vehiclePBRVS);
			vehBindPS(depthPS, "depthprepass_ps");
			RxD3D9InstanceData *di = (RxD3D9InstanceData *)(resEntryHeader + 1);
			int dpMeshes = 0;
			for(int n = resEntryHeader->numMeshes; n--; di++){
				RpMaterial *mat = di->material;
				if(!mat) continue;
				const char *texNameP = mat->texture ? mat->texture->name : "";
				int surfTypeP = VehShaders_GetSurfaceType(texNameP);
				bool zeroAlphaP = mat->color.alpha == 0;
				bool hasAlphaP = di->vertexAlpha != 0 || mat->color.alpha != 255;
				int modelIndexP = VehShaders_GetModelIndex(object);
				const VehMeshClass mc = vehClassifyMesh(mat, texNameP, surfTypeP,
				                                        hasAlphaP, di->vertexAlpha,
				                                        modelIndexP, nodeName);
				if(mc.skip) continue;
				if(mc.path == VEHMESH_GLASS || mc.path == VEHMESH_LIGHT) continue;
				int tacClsP = TAC_UNKNOWN;
				if(config->texAlphaClassify && mat->texture && mat->texture->raster)
					tacClsP = vehClassifyTextureAlpha(mat->texture);
				const bool matPaintMarkerP = (mat->color.alpha == 16);
				const bool matTranslucentP = (mat->color.alpha != 255 && !matPaintMarkerP);
				int blendP = (di->vertexAlpha != 0) || matTranslucentP;
				if(tacClsP == TAC_FADED) blendP = 1;
				else if(tacClsP == TAC_OPAQUE || tacClsP == TAC_CUTOUT) blendP = 0;
				if(blendP != 0) continue;
				D3D9Render(resEntryHeader, di);
				dpMeshes++;
			}
			QuarterDepth_End();
			// Prepass dirtied VS/PS; reset dedupe so main loop rebinds cleanly.
			vehDedupeInit(&vehDedupe);
			vehConstFamily = VEH_CONST_FAMILY_NONE;
			if(dbglog_throttle("DepthBatchVeh"))
				dbglog("[DepthBatch] veh atomic prepass: meshes=%d drawn=%d (batched)", (int)resEntryHeader->numMeshes, dpMeshes);
		}else{
			QuarterDepth_End();
		}
	}

	// ---- Sun-map caster batch (shadow overhaul lane; report section 5) ----
	// Mirrors buildingPipe.cpp's per-mesh M1 caster so VEHICLES cast into the
	// sun map, not just buildings: depth-only draw of every opaque/cutout mesh
	// of this atomic from the sun (sunShadow.cpp R32F map). Same geometry gate
	// as the quarter-res prepass above (PBR VS, main camera, not spheremap)
	// PLUS the prepass consumer gate: with no receiver depth (g_ssaoDepthTex)
	// the composite can never run, so the caster draws would be pure waste.
	// SunShadow_Enabled() is the master switch (shadowStyle umbrella /
	// sunShadowEnable), so off is zero work. Begin saves VS c0-c3 (the camera
	// WVP this callback uploaded at :2638), RT/DS/viewport/states/PS
	// c210-c214; End restores all of it, so the main mesh loop below sees
	// exactly the state this callback set up. The WVP and world matrix are
	// recomputed locally (pure math, same values as :2638/:2639 - `transform`
	// itself was overwritten with the world matrix for the c30 upload).
	if(SunShadow_Enabled() && vehiclePBRVS && VehiclePBR_Modern && !gRenderingSpheremap
	   && Scene.camera && (RwCamera*)RWSRCGLOBAL(curCamera) == Scene.camera
	   && config
	   && (config->depthPrepassEnable || config->ssaoEnable
	       || config->smaaEnable || config->velocityBufferEnable)){
		void *shadowPS = SunShadow_GetCasterPS();
		if(shadowPS){
			float casterWVP[16], casterWorld[16];
			pipeGetComposedTransformMatrix(atomic, casterWVP);
			vehSanitizeMatrix16(casterWVP);
			pipeGetWorldMatrix(casterWorld);
			vehSanitizeMatrix16(casterWorld);
			RxD3D9InstanceData *di = (RxD3D9InstanceData *)(resEntryHeader + 1);
			int scMeshes = 0;
			for(int n = resEntryHeader->numMeshes; n--; di++){
				RpMaterial *mat = di->material;
				if(!mat) continue;
				const char *texNameS = mat->texture ? mat->texture->name : "";
				int surfTypeS = VehShaders_GetSurfaceType(texNameS);
				bool hasAlphaS = di->vertexAlpha != 0 || mat->color.alpha != 255;
				int modelIndexS = VehShaders_GetModelIndex(object);
				const VehMeshClass mc = vehClassifyMesh(mat, texNameS, surfTypeS,
				                                        hasAlphaS, di->vertexAlpha,
				                                        modelIndexS, nodeName);
				if(mc.skip) continue;
				if(mc.path == VEHMESH_GLASS || mc.path == VEHMESH_LIGHT) continue;
				int tacClsS = TAC_UNKNOWN;
				if(config->texAlphaClassify && mat->texture && mat->texture->raster)
					tacClsS = vehClassifyTextureAlpha(mat->texture);
				const bool matPaintMarkerS = (mat->color.alpha == 16);
				const bool matTranslucentS = (mat->color.alpha != 255 && !matPaintMarkerS);
				int blendS = (di->vertexAlpha != 0) || matTranslucentS;
				if(tacClsS == TAC_FADED) blendS = 1;
				else if(tacClsS == TAC_OPAQUE || tacClsS == TAC_CUTOUT) blendS = 0;
				if(blendS != 0) continue;
				// s0 = this mesh's diffuse (the caster PS clips on its alpha
				// for cutouts; stage 0 is unbound by SunShadow_* themselves).
				vehDedupeTexture(&vehDedupe, mat->texture, 0);
				if(SunShadow_Begin(casterWVP, casterWorld,
				                   tacClsS == TAC_CUTOUT ? 1 : 0)){
					vehBindPS(shadowPS, "sunshadow_veh_caster_ps");
					D3D9Render(resEntryHeader, di);
					vehBindPS(VehiclePBR_Modern, "vehpbr_ps_after_sunshadow");
					SunShadow_End();
					scMeshes++;
				}
			}
			// The shadow binds dirtied the dedupe caches: reset exactly like
			// the prepass bracket above so the main loop rebinds cleanly.
			vehDedupeInit(&vehDedupe);
			vehConstFamily = VEH_CONST_FAMILY_NONE;
			if(scMeshes && dbglog_throttle("SunShadowVeh"))
				dbglog("[SunShadow] veh atomic caster: meshes=%d drawn=%d",
				       (int)resEntryHeader->numMeshes, scMeshes);
		}
	}

	for(; numMeshes--; instancedData++){
		material = instancedData->material;
		if(!material)
			continue;

		// Zero material alpha: defer the skip until the mesh is classified.
		// Glass/light meshes still draw at alpha 0 (the glass shader floors
		// opacity at 1/3); only non-glass/non-light meshes are dropped.
		bool zeroAlpha = instancedData->material->color.alpha == 0;

		vehDedupeTexture(&vehDedupe, vehMaterialTexture(material), 0);

		hasAlpha = instancedData->vertexAlpha != 0 || instancedData->material->color.alpha != 255;
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)hasAlpha);
		// Layer-(2) mirror — same desync as vehiclePipe_setupMaterial: the rw
		// set no-ops against an unchanged cache and leaves D3DRS_ALPHABLENDENABLE
		// at the Switch's FALSE baseline, so the opaque path's D3D9RenderDual
		// gate reads blend-off and drops the dual pass. Force L2 so the
		// per-mesh alpha actually reaches the gate and the device flush.
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, hasAlpha ? TRUE : FALSE);

	// ================================================================
	// Vehicle glass system (skygfx core — like carcols/timecycle)
	// All color/tint data computed here, passed to shader as constants
	// ================================================================

	// ================================================================
	// Vehicle subsystem — all classification via veh_shaders bridge
	// ================================================================
	const char *texName = material->texture ? material->texture->name : "";
	int modelIndex = VehShaders_GetModelIndex(object);
	// Classify the texture name ONCE per mesh. GetSurfaceType runs 30-60
	// strstri probes (memoized in veh_shaders.cpp, but every query is still
	// a bridge call) and the glass guard, tail/head split, tire test and the
	// opaque paint BRDF below all consume this same verdict.
	int surfType = VehShaders_GetSurfaceType(texName);

	// Glass/light/tire classification is vehicle_glass.cpp's
	// vehClassifyMesh() (decision only): the callback acts on the verdict
	// and keeps every draw and render-state force below.
	// legacyFaithful (V13): unreachable - the callback head forwards to the
	// vanilla PC callback under legacyFaithful, so the texture/surface
	// heuristic routing never runs; vanilla node-name/material-alpha routing
	// (VehicleModelInfo.cpp:948-972) stands.
	const VehMeshClass meshClass = vehClassifyMesh(material, texName, surfType,
	                                               hasAlpha, instancedData->vertexAlpha,
	                                               modelIndex, nodeName, atomic);
	bool isGlassMesh = meshClass.path == VEHMESH_GLASS;
	bool isLightMesh = meshClass.path == VEHMESH_LIGHT;
	bool isHeadlight = meshClass.isHead;
	bool isTaillight = meshClass.isTail;
	bool isTireMesh  = meshClass.isTire;
	bool glassDemoted = meshClass.glassDemoted;	// the guard moved this mesh off the glass path

	if(meshClass.skip)
		continue;

	// ================================================================
	// GLASS + LIGHT PATH — alpha-blended glass shader
	// ================================================================
	// Register audit (finding #3): this branch sets exactly what
	// Glass_Vehicle declares. Glass_Vehicle.hlsl reads s0/s1/s3 plus c1,
	// c12, c22, c23 and c25-c28 (no c0/c19) — so PS c24 (ambientColor), the c45/c48-c111
	// Forward+ block, c46 (layer bitmask), c29 and s2/s4/s5 still have no
	// consumer here and uploading them would be dead weight rather than a
	// fix. c25-c27 (view rotation) ARE needed and are uploaded once for
	// EVERY Env-cb mesh path at :1690 — that was the earlier "glass env UVs
	// collapse -> washed white" bug. s3 (iblTex) + c28 (skyParams) are bound
	// per glass mesh below for the IBL sky mix (residual from the glass
	// parity lane). The VS side (main_vehiclePBR, shared by
	// glass/rubber/opaque) does need c4/c5/c12 (lights, cb level :1701) and
	// c28 (lit-colour floor, :1747); both are uploaded before the mesh loop,
	// so all three paths inherit them. (VS c28 and PS c28 are separate
	// register spaces.)
	if((isGlassMesh || isLightMesh) && Glass_Vehicle){		// Resolver: glass opacity gain (vehGlassOpacity slider / style preset;
		// MODERN = 1.0 -> exact material alpha/255 as before).
		float opacity = (float)material->color.alpha / 255.0f * vp.glassOpacity;

		// Glass_Vehicle is NOT a PBR shader: its c22 = glassParams and
		// c23 = lightParams (see Glass_Vehicle.hlsl). Both sub-branches fill
		// the tuple locals below and upload through the ONE vehDedupePBR
		// site after the branch, so the pair has a single upload site and the
		// dedupe cache always describes the registers. Entering the glass
		// family invalidates the cache first (vehPBRConstFamilyEnter), so a
		// glass/light mesh that follows a PBR paint or rubber mesh in the
		// same atomic can never inherit that family's c22/c23 tuple. The
		// "never upload c22/c23 manually" rule targets the PBR shaders
		// (VehiclePBR_Modern / buildingPBRPS), not this glass path.
		float glassC22[3] = { 1.0f, 1.0f, 1.0f };	// tint rgb
		float glassC23[3] = { 0.0f, 0.0f, 0.0f };	// isLight, lightBoost, lensSpecStrength
		float coverRough = 0.0f;			// light draws: c22.w cover roughness
									// (glass draws upload opacity instead)
		if(isLightMesh){
			float ltR, ltG, ltB, lightBoost;
			// The getters already return the de-yellowed lens tints
			// (veh_shaders.cpp) — vehLensLightTint() consumes them as-is and
			// applies the per-model blackout policy (vehicle_glass.cpp) on
			// top; never re-apply the formula here (parity delta #6, ref
			// :3747-3757).
			vehLensLightTint(modelIndex, isTaillight, &ltR, &ltG, &ltB, &lightBoost);

			// Broken/damaged light guard: a missing texture (NULL raster) is
			// substituted with gpWhiteTexture (vehicle_specular.cpp
			// vehMaterialTexture), so the lens path samples WHITE and combines
			// with full boost into a flat white blob. Keep lens hue but dim the
			// INTERIOR (tint x0.18, boost <=0.25) so damaged lights read as dark
			// lens-coloured glass, never flat white. Textured lights keep the
			// normal emissive boost. Composition with the new cover spec
			// (Glass_Vehicle light branch): this dim rides the tint exactly once;
			// the spec lobe's white-tint floor lerp(1,tint,0.35) keeps >= ~0.71
			// of the lobe, so a broken lens STILL catches the sun highlight
			// (no double-dim), and its cover roughness goes 0.18 -> 0.45.
			const bool lightTexMissing = vehMaterialTexMissing(material);
			coverRough = 0.18f;	// intact cover: low-roughness glass/plastic
			if(lightTexMissing){
				ltR *= 0.18f; ltG *= 0.18f; ltB *= 0.18f;
				lightBoost = min(lightBoost, 0.25f);
				coverRough = 0.45f;	// broken cover: rougher, broader/dimmer lobe
			}

			// c22 = lens tint + COVER ROUGHNESS in .w (opacity is NOT read by
			// the light branch — alpha is forced 1.0 in Glass_Vehicle — so .w
			// is free on light draws), c23 = {isLight, light boost,
			// LENS-SPEC STRENGTH, 0}.
			// c23.z was hard-0 here (tintStrength had no light consumer); the
			// shader now reads it as the cover GGX spec strength, driven by the
			// existing slider vehGlassFresnel (the cover IS glass — sliders
			// win; modern preset 1.0 = identity), x0.6 on a broken lens.
			glassC22[0] = ltR; glassC22[1] = ltG; glassC22[2] = ltB;
			glassC23[0] = 1.0f; glassC23[1] = lightBoost;
			glassC23[2] = vp.glassFresnel * (lightTexMissing ? 0.6f : 1.0f);
			// Diagnostic: which path/tint the light mesh actually took. surf +
			// matCol are what a future capture needs to decide the shared-atlas
			// front/rear case (vehiclelights128 is one texture and its runtime
			// material colour is white on every logged mesh, so matRed can
			// never split it).
			{
				// vehReceiptGate: first 8 light receipts, then on a
				// texture/tint/state change after ~5 s, else a forced ~10 s
				// summary. The old `lgtLog % 300` counted light-mesh DRAWS
				// (4,198 [VehLight] lines/run at traffic density).
				static vehReceiptGate s_lgtGate = { 0, 0 };
				static const char *s_lgtTex = NULL;
				static int s_lgtSurf = -1, s_lgtAlpha = -1;
				static int s_lgtHead = -1, s_lgtTail = -1;
				static unsigned int s_lgtR = 0, s_lgtG = 0, s_lgtB = 0;
				const int lgtAlpha = material->color.alpha;
				const unsigned int lgtR = (unsigned)material->color.red;
				const unsigned int lgtG = (unsigned)material->color.green;
				const unsigned int lgtB = (unsigned)material->color.blue;
				const bool lgtChanged = (texName != s_lgtTex || surfType != s_lgtSurf
					|| lgtAlpha != s_lgtAlpha
					|| (isHeadlight ? 1 : 0) != s_lgtHead
					|| (isTaillight ? 1 : 0) != s_lgtTail
					|| lgtR != s_lgtR || lgtG != s_lgtG || lgtB != s_lgtB);
				if(s_lgtGate.armed(lgtChanged)){
					s_lgtTex = texName;
					s_lgtSurf = surfType;
					s_lgtAlpha = lgtAlpha;
					s_lgtHead = isHeadlight ? 1 : 0;
					s_lgtTail = isTaillight ? 1 : 0;
					s_lgtR = lgtR;
					s_lgtG = lgtG;
					s_lgtB = lgtB;
					dbglog("[VehLight] frame=%u tex='%s' surf=%d head=%d tail=%d tint=(%.2f,%.2f,%.2f) alpha=%d matCol=(%u,%u,%u)",
						RWSRCGLOBAL(renderFrame), texName ? texName : "", surfType, isHeadlight, isTaillight, ltR, ltG, ltB, material->color.alpha,
						(unsigned)material->color.red, (unsigned)material->color.green, (unsigned)material->color.blue);
				}
			}
			// [VehLightTod] - NEW line, own gate (final-fixes-approval §3a).
			// [VehLight] and [VehPBRConst] above keep their exact formats
			// (frozen contracts); this only adds the two fields the lens
			// capture-first plan needs:
			//   side   = geoLightSide value (+1 head, -1 tail, 0 unknown).
			//            The side=0 count is the lenscrack/misclass evidence:
			//            those lenses are split by the name / material-colour
			//            hint instead of geometry.
			//   nightK = the TOD factor the boost actually used (0 = day ->
			//            boost byte-identical to the constant 1.5 / 1.2;
			//            1 = full night -> tail 2.025, head 1.5).
			// Bounded: first 8 receipts, then on a side/head/tail/nightK
			// change after ~5 s, else one forced ~10 s summary (same
			// vehReceiptGate shape as [VehLight]). nightK is quantised to
			// 1/100 so the continuous timecycle interpolation does not
			// re-arm the gate every frame.
			{
				static vehReceiptGate s_ltodGate = { 0, 0 };
				static int s_ltodSide = 99, s_ltodHead = -1, s_ltodTail = -1;
				static int s_ltodNightK = -1;
				const float ltodNightK = vehLightNightK();
				const int ltodSide = vehLightSideProbe(atomic, material);
				const int ltodNightQ = (int)(ltodNightK * 100.0f + 0.5f);
				const bool ltodChanged = (ltodSide != s_ltodSide
					|| (isHeadlight ? 1 : 0) != s_ltodHead
					|| (isTaillight ? 1 : 0) != s_ltodTail
					|| ltodNightQ != s_ltodNightK);
				if(s_ltodGate.armed(ltodChanged)){
					s_ltodSide = ltodSide;
					s_ltodHead = isHeadlight ? 1 : 0;
					s_ltodTail = isTaillight ? 1 : 0;
					s_ltodNightK = ltodNightQ;
					dbglog("[VehLightTod] frame=%u model=%d side=%d head=%d tail=%d nightK=%.2f boost=%.2f tex='%s'",
						RWSRCGLOBAL(renderFrame), modelIndex, ltodSide,
						isHeadlight ? 1 : 0, isTaillight ? 1 : 0,
						ltodNightK, lightBoost, texName ? texName : "");
				}
			}
			// Vehicle-domain light source: a drawn headlight lens at night
			// submits one cluster emitter at this vehicle's front bumper so
			// neighbouring cars (and parked cars beside it) receive headlight
			// spill - vanilla SA has no such light (only a ground decal).
			vehSubmitHeadlightEmitter(atomic, vehLightSideProbe(atomic, material),
			                          vehLightNightK());
		}else{
			float gtR, gtG, gtB, gtStr;
			// Per-model policy: the cop blackout glass preset is kept only
			// for the documented stealth/FBI models; a marked cruiser gets
			// the same see-through neutral as the taxi.
			vehLensGlassTint(modelIndex, &gtR, &gtG, &gtB, &gtStr);

			// c22 = glass tint + opacity, c23 = {0, 0, glass strength, 0}.
			// Resolver: glassFresnel gain (vehGlassFresnel slider / style preset;
			// MODERN = 1.0 -> exact gtStr as before).
			glassC22[0] = gtR; glassC22[1] = gtG; glassC22[2] = gtB;
			glassC23[0] = 0.0f; glassC23[1] = 0.0f; glassC23[2] = gtStr * vp.glassFresnel;
			// [LensFinal] one receipt per run for the first classic cruiser and
			// the first blacked-out model: the exact c22/c23 uploaded for this
			// mesh and the single policy owner. Class/name come from
			// veh_shaders.cpp's LensPolicy table - never a second table here.
			{
				static int doneCruiser = 0, doneBlackout = 0;
				int pol = VehShaders_GetLensPolicy(modelIndex);
				bool first = (pol == 0)
					? (IsVehicleCopByID(modelIndex) && !doneCruiser)
					: !doneBlackout;
				if(first){
					if(pol == 0) doneCruiser = 1; else doneBlackout = 1;
					dbglog("[LensFinal] model=%d name='%s' c22=(%.2f,%.2f,%.2f,%.2f) c23=(%.2f,%.2f,%.2f,%.2f) owner=%s",
					       modelIndex, VehShaders_GetLensPolicyName(modelIndex),
					       gtR, gtG, gtB, opacity, 0.0f, 0.0f, gtStr, 0.0f,
					       "veh_shaders");
				}
			}
			// Diagnostic: flag light-looking textures that were classified GLASS
			// (they'd get the window tint instead of the lens params)
			{
				static int glsLog = 0;
				bool looksLight = texName && (strstr(texName, "light") || strstr(texName, "Light"));
				if(looksLight && glsLog++ % 300 == 0)
					dbglog("[VehGlass] frame=%u GLASS-CLASSIFIED-LIGHT tex='%s' alpha=%d tint=(%.2f,%.2f,%.2f)",
						RWSRCGLOBAL(renderFrame), texName, material->color.alpha, gtR, gtG, gtB);
			}
		}

		// Single c22/c23 upload site for glass + light. Entering the glass
		// family invalidates the dedupe cache on a family switch, so the
		// upload below is guaranteed to land on the device for the first
		// glass/light mesh after any PBR paint / rubber mesh.
		const bool glassConstForced = vehPBRConstFamilyEnter(&vehDedupe, &vehConstFamily,
		                                                      VEH_CONST_FAMILY_GLASS);
		// ONE [Veh] receipt for the glass/lens route (same change-gated line as
		// the opaque path; the resolver's glass gains are in the same line).
		Veh_Receipt(vp, isLightMesh ? "light" : "glass",
		            isLightMesh ? "light" : "glass", texName, 0, 0);
		// c22.w register content: glass draws upload material opacity; light
		// draws upload the cover roughness (opacity is unused on the light
		// branch — alpha forced 1.0 — so .w is free there).
		const float c22w = isLightMesh ? coverRough : opacity;
		vehDedupePBR(&vehDedupe, glassC22[0], glassC22[1], glassC22[2], c22w,
		             glassC23[0], glassC23[1], glassC23[2]);
		// [VehPBRConst] bounded c22/c23 contract receipt (same vehReceiptGate:
		// first 8, change after >=5 s, 60 s summary) - proves the tuple the
		// glass/light draw receives and whether a family switch forced it.
		{
			static vehReceiptGate s_constGate = { 0, 0 };
			static const char *s_constTex = NULL;
			static int s_constLight = -1, s_constForced = -1;
			const bool constChanged = (texName != s_constTex
				|| (isLightMesh ? 1 : 0) != s_constLight
				|| (glassConstForced ? 1 : 0) != s_constForced);
			if(s_constGate.armed(constChanged)){
				s_constTex = texName;
				s_constLight = isLightMesh ? 1 : 0;
				s_constForced = glassConstForced ? 1 : 0;
				dbglog("[VehPBRConst] frame=%u path=%s tex='%s' forced=%d "
				       "c22=(%.3f,%.3f,%.3f,%.3f) c23=(%.3f,%.3f,%.3f,%.3f)",
				       (unsigned)RWSRCGLOBAL(renderFrame),
				       isLightMesh ? "light" : "glass", texName ? texName : "",
				       glassConstForced ? 1 : 0,
				       glassC22[0], glassC22[1], glassC22[2], c22w,
				       glassC23[0], glassC23[1], glassC23[2], 0.0f);
			}
		}

		// VS c19 = matCol only: Glass_Vehicle declares no PS c19, so the old
		// sRGB→linear PS mirror was dead weight and is gone.
		vehUploadMatCol(flags, material, REG_matCol);
		surfProps.ambient = vehFiniteOr0(material->surfaceProps.ambient);
		surfProps.specular = 0.0f; // C1: glass/light path has no spec term (stale-mesh guard)
		surfProps.diffuse = vehFiniteOr0(material->surfaceProps.diffuse);
		// VS c20 only: Glass_Vehicle declares no PS c0 (the old PS mirror was dead).
		RwD3D9SetVertexShaderConstant(REG_surfProps, &surfProps, 1);

		// VS c21 = {0, 0, 0, shininess}. Glass_Vehicle reads COLOR0 only (its
		// c1 is tanHalfFov/lightmult, not fresnel), so the VS EnvColor rim this
		// feeds has no consumer: envFresnel stays out (x = 0). .w stays 1.0 so
		// EnvColor.a can never leave the 0..1 range if a future PS reads it.
		float glassFxVS[4] = { 0.0f, 0, 0, 1.0f };
		RwD3D9SetVertexShaderConstant(21, glassFxVS, 1);
		// PS c1.xy = camera view-window tanHalfFov — the glass PS projects its
		// env UVs with the same perspective projection the body path uses
		// (see Glass_Vehicle.hlsl); .z keeps lightmult for parity.
		float gtanX = 0.65f, gtanY = 0.45f;
		if(Scene.camera){
			gtanX = Scene.camera->viewWindow.x;
			gtanY = Scene.camera->viewWindow.y;
			if(!(gtanX > 1e-4f) || !vehFinite(gtanX)) gtanX = 0.65f;
			if(!(gtanY > 1e-4f) || !vehFinite(gtanY)) gtanY = 0.45f;
		}
		float glassFxPS[4] = { gtanX, gtanY, fxParams.lightmult, 0 };
		RwD3D9SetPixelShaderConstant(1, glassFxPS, 1);

		// Which sampler binds/guards this draw needs is a vehicle_glass.cpp
		// decision (vehPlanGlassSamplers); the binds stay here.
		const VehGlassSamplerPlan samp = vehPlanGlassSamplers(isLightMesh,
			gRenderingSpheremap, isIndoor);
		// Env map on stage 1 — guard against D3D9 feedback loop during sphere render
		vehDedupeTexture(&vehDedupe, samp.bindEnv ? reflectionTex : NULL, 1);
		// s1 inherits sampler state (RW's SetTexture only pushes the raster):
		// force LINEAR min/mag/mip, addressing stays the asset's.
		vehForceEnvSampler(d3d9device, 1, samp.clampEnv);

		// BP cube env snapshot on stage 6 for glass/lens reflections.
		extern bool EnvCubeAvailable(void);
		extern IDirect3DCubeTexture9* EnvCubeGetSnapshot(void);
		IDirect3DDevice9 *dev = d3d9device;
		IDirect3DCubeTexture9 *envCube = (!gRenderingSpheremap && !isIndoor && samp.bindEnv && EnvCubeAvailable()) ? EnvCubeGetSnapshot() : NULL;
		// Bind s6 only when a cube snapshot exists (skip the bind and the
		// sampler states entirely when there is nothing to bind).
		// Hoisted: sampler states are uniform; texture bind deduped per atomic.
		if(envCube && dev){
			if(vehLastEnvCube != envCube){
				dev->SetTexture(6, envCube);
				vehLastEnvCube = envCube;
			}
			if(!vehS6SamplerSet){
				dev->SetSamplerState(6, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
				dev->SetSamplerState(6, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
				dev->SetSamplerState(6, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
				dev->SetSamplerState(6, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
				dev->SetSamplerState(6, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
				dev->SetSamplerState(6, D3DSAMP_ADDRESSW, D3DTADDRESS_CLAMP);
				vehS6SamplerSet = true;
			}
		}

		// IBL sky mix inputs (parity with the opaque PBR branch): s3 = g_iblTex,
		// c28 = skyParams {skyTop rgb, skyReflectStrength}. Glass_Vehicle samples
		// s3 for the IBL tint/sky blend and c28 for the upward sky term. s3 is
		// gated in the shader on the sample having content; c28 is NOT (its
		// comment: the sky tint is driven by the params themselves), so a stale
		// c28 from a previous glass mesh still tints whatever comes next.
		// gRenderingSpheremap: this cb also runs while the reflection RT is
		// being rendered into (same reason s1 is NULL above) — never bind or
		// sample the capture RT as s3. Indoors has no sky: s3 stays NULL there
		// (same rule as the opaque/rubber paths).
		//
		// LIGHT MESHES: no sky/IBL at all. A lens is not a window: the sky mix
		// is what puts the blue cast on a lens whose tint is the near-white
		// headlight (vehiclelights128 is one front+rear atlas with a white
		// runtime material colour, so its rear half is always classified
		// HEADLIGHT). The env-map gloss (s1) stays; only the sky term goes.
		extern IDirect3DTexture9 *g_iblTex;
		if(dev){
			// s3 may be unbound (no IBL capture, sphere-map pass, indoors),
			// but c28 must NOT follow it: Glass_Vehicle reads skyParams
			// unconditionally (:89-90), and skipping the upload when
			// g_iblTex was NULL left the previous mesh's / pass's sky tint
			// active. Texture bind stays gated; the constant always lands.
			dev->SetTexture(3, samp.bindIbl ? g_iblTex : NULL);
			vehForceEnvSampler(dev, 3, samp.clampIbl);
			// PS c28 = skyParams. Lights get an explicit zero (never a stale
			// sky); glass gets the same source/values as the opaque branch.
			float skyP[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			if(samp.fillSky){
				skyP[0] = CTimeCycle__m_CurrentColours.skyTopR / 255.0f;
				skyP[1] = CTimeCycle__m_CurrentColours.skyTopG / 255.0f;
				skyP[2] = CTimeCycle__m_CurrentColours.skyTopB / 255.0f;
				skyP[3] = refl.skyReflect;  // skyReflectStrength — how much sky tints upward reflections
			}
			RwD3D9SetPixelShaderConstant(28, skyP, 1);
			// c46.z = env cube snapshot bound on s6 (BP dynamic cube).
			float layerCfg[4] = { 0.0f, (samp.bindIbl && g_iblTex) ? 1.0f : 0.0f, (envCube != NULL) ? 1.0f : 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(46, layerCfg, 1);
			// F1 (perf-verify): these per-mesh writes (c46.x=0 for glass/light,
			// possibly zeroed c28 for lights) clobber the hoisted per-atomic
			// opaque c46/c28 - flag it so the NEXT opaque mesh of this atomic
			// re-asserts them instead of drawing with PBR layers off.
			sharedConstsClobbered = true;
		}

		// [VehGlassRefl] bounded receipt (first 8 MAIN-PASS glass/light draws +
		// on change, >= 5 s spacing): proves the window/lens reflection inputs
		// reached the device - s1 env bound (dims) + s1ok + s3 IBL + c28 sky +
		// material opacity. Capture-pass draws are skipped (s1 is NULL there by
		// design, same reason as [VehRefl]). No per-draw flood: static budget.
		if(!gRenderingSpheremap){
			extern RwTexture *reflectionTex;
			static unsigned int s_grN = 0;
			static DWORD s_grLastMs = 0;
			static const char *s_grTex = NULL;
			static int s_grGlass = -1, s_grEnv = -1, s_grIbl = -1;
			RwRaster *grRas = (reflectionTex && reflectionTex->raster) ? reflectionTex->raster : NULL;
			const int grEnv = (grRas && grRas->width > 0 && grRas->height > 0) ? 1 : 0;
			const int grIbl = (dev && g_iblTex && !isIndoor) ? 1 : 0;
			int grS1 = 0;
			if(dev){
				IDirect3DBaseTexture9 *t1 = NULL;
				if(SUCCEEDED(dev->GetTexture(1, &t1))){
					grS1 = (t1 != NULL) ? 1 : 0;
					if(t1) t1->Release();
				}
			}
			const int grGlass = isGlassMesh ? 1 : 0;
			const DWORD nowMs = GetTickCount();
			const bool grChanged = (texName != s_grTex || grGlass != s_grGlass
				|| grEnv != s_grEnv || grIbl != s_grIbl);
			if(s_grN < 8u || (grChanged && (DWORD)(nowMs - s_grLastMs) >= 5000u)){
				// True shader-visible flag: s6 is bound only when envCube
				// (which already encodes the bind gates) is non-NULL.
				const int grCube = (envCube != NULL) ? 1 : 0;
				dbglog("[VehGlassRefl] frame=%u n=%u tex='%s' glass=%d light=%d opacity=%.2f envBound=%d s1ok=%d dims=%dx%d fmt=0x%X ibl=%d s3=%p sky=(%.2f,%.2f,%.2f,%.2f) pipe=%d cube=%d",
				       (unsigned)RWSRCGLOBAL(renderFrame), s_grN,
				       texName ? texName : "", grGlass, isLightMesh ? 1 : 0,
				       (float)material->color.alpha / 255.0f,
				       grEnv, grS1,
				       grRas ? grRas->width : 0, grRas ? grRas->height : 0,
				       grRas ? (unsigned)grRas->cFormat : 0u,
				       grIbl, (void*)((grIbl && g_iblTex) ? g_iblTex : NULL),
				       CTimeCycle__m_CurrentColours.skyTopR / 255.0f,
				       CTimeCycle__m_CurrentColours.skyTopG / 255.0f,
				       CTimeCycle__m_CurrentColours.skyTopB / 255.0f,
				       refl.skyReflect,
				       config ? (int)config->vehiclePipe : -1,
				       grCube);
				s_grN++;
				s_grLastMs = nowMs;
				s_grTex = texName;
				s_grGlass = grGlass;
				s_grEnv = grEnv;
				s_grIbl = grIbl;
			}
		}

		// Row 19: snapshot the EXACT pre-draw alpha/blend bundle across all
		// three layers (rw cache / RW driver cache / raw device) BEFORE any
		// force below, so the hand-back after the draw restores exactly what
		// this draw received (identity restore, not canonicalisation).
		VehGlassAlphaState glassSaved;
		vehGlassAlphaSave(&glassSaved);
		// Z depth state is zstate.h's: capture the entry triple here (the
		// light branch forces ZWRITE off for its draw) and hand it back in
		// the __finally fence below. The rwRENDERSTATEZWRITEENABLE write
		// stays - layer 1 (rw cache) has no ZState API.
		ZState zEntry;
		ZState_Save(&zEntry);
		// The whole force + draw block is fenced: the [Glass] saved bundle
		// (alpha/blend across three layers + ZState + address) is handed back
		// in the __finally on the normal return AND on a fault in any force,
		// probe, bind or the draw itself (the exception keeps unwinding).
		VehGlassDeviceBundle glassDuring = { 0, 0, 0, 0, 0, 0, 0 };
		__try {
		RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);

		if(isLightMesh){
			// Light sprites (headlight/taillight lens + glow) are the vehicle
			// pipe's corona analogue: a soft-edged additive quad. Every state
			// below is forced through ALL THREE layers (rw cache -> RW driver
			// cache -> raw device) because the rw set is a no-op when the cache
			// already holds the value while the device may hold anything
			// (postfx raw writes / Im2D passes). A device stuck on
			// ALPHABLENDENABLE=FALSE turns the soft glow into an opaque quad -
			// its black texels written straight = the black halo/streaks
			// around light sources.
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
			RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_ALWAYS);
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
			ZState_ForceZWrite(FALSE, "veh_glassLight");
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			RwD3D9SetRenderState(D3DRS_SRCBLEND, (RwUInt32)D3DBLEND_SRCALPHA);
			RwD3D9SetRenderState(D3DRS_DESTBLEND, (RwUInt32)D3DBLEND_ONE);
			RwD3D9SetRenderState(D3DRS_BLENDOP, (RwUInt32)D3DBLENDOP_ADD);
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
				d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			}
		}else{
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			// Glass must blend even when the material reports alpha 255 and no
			// vertex alpha - with blend OFF the window texel is written opaque
			// (black windows). Force it through rw cache + driver + device; the
			// restore block below hands the per-mesh value back.
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			// Same three-layer force for the blend factors and the alpha test
			// as the light path above. The alpha function is declared ALWAYS
			// in the rw cache earlier in this branch, but that write only
			// reaches the device when layer 1 actually changes; a raw
			// GREATER/0x60 left by the opaque path's CUTOUT draw (or postfx
			// raw writes) would survive into this draw and discard every
			// glass fragment whose alpha (0.28..0.72) sits below the ref -
			// the pane then reads as an opaque dark window. Factors get the
			// same treatment so the pair this draw uses is the pair the probe
			// below reports, not a stale device leftover.
			RwD3D9SetRenderState(D3DRS_SRCBLEND, (RwUInt32)D3DBLEND_SRCALPHA);
			RwD3D9SetRenderState(D3DRS_DESTBLEND, (RwUInt32)D3DBLEND_INVSRCALPHA);
			RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_ALWAYS);
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
				d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
			}
		}

		// [VehGlass2] bounded probe: the black-glass evidence line.
		// Reports what THIS draw got: texture name, surface verdict, the
		// per-texture alpha class (TAC), the alpha decision inputs and the
		// DEVICE blend/alpha-test state actually applied (L3, not the rw
		// cache - a cache/device split is exactly what the three-layer forces
		// around this draw exist for). vehReceiptGate (first 8 process
		// receipts, then a tex/surface/alpha-contract change after >=5 s,
		// else a 60 s summary) replaces the old wall-time-only 2 s
		// dbglog_throttle, which re-printed for the whole run regardless of
		// change (155 lines/285 s). The TAC classify and the six
		// GetRenderState reads stay INSIDE the armed branch, so a suppressed
		// draw pays only the cheap tuple compare.
		static vehReceiptGate s_glass2Gate = { 0, 0 };
		static const char *s_g2Tex = NULL;
		static int s_g2Surf = -1, s_g2Glass = -1, s_g2Light = -1;
		static int s_g2Head = -1, s_g2Tail = -1, s_g2MatA = -1;
		static int s_g2HasA = -1, s_g2ZeroA = -1, s_g2Sphere = -1;
		static int s_g2Opacity = -1;
		const int g2Opacity = (int)(opacity * 100.0f + 0.5f);
		const bool g2Changed = (texName != s_g2Tex || surfType != s_g2Surf
			|| (isGlassMesh ? 1 : 0) != s_g2Glass || (isLightMesh ? 1 : 0) != s_g2Light
			|| (isHeadlight ? 1 : 0) != s_g2Head || (isTaillight ? 1 : 0) != s_g2Tail
			|| (int)material->color.alpha != s_g2MatA || (hasAlpha ? 1 : 0) != s_g2HasA
			|| g2Opacity != s_g2Opacity || (zeroAlpha ? 1 : 0) != s_g2ZeroA
			|| (gRenderingSpheremap ? 1 : 0) != s_g2Sphere);
		if(s_glass2Gate.armed(g2Changed)){
			s_g2Tex = texName;
			s_g2Surf = surfType;
			s_g2Glass = isGlassMesh ? 1 : 0;
			s_g2Light = isLightMesh ? 1 : 0;
			s_g2Head = isHeadlight ? 1 : 0;
			s_g2Tail = isTaillight ? 1 : 0;
			s_g2MatA = (int)material->color.alpha;
			s_g2HasA = hasAlpha ? 1 : 0;
			s_g2Opacity = g2Opacity;
			s_g2ZeroA = zeroAlpha ? 1 : 0;
			s_g2Sphere = gRenderingSpheremap ? 1 : 0;
			int tacCls = TAC_UNKNOWN;
			if(material->texture && material->texture->raster)
				tacCls = vehClassifyTextureAlpha(material->texture);
			DWORD devBlend = 0, devSrc = 0, devDst = 0;
			DWORD devAFunc = 0, devARef = 0, devATest = 0;
			if(d3d9device){
				d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend);
				d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
				d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
				d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &devAFunc);
				d3d9device->GetRenderState(D3DRS_ALPHAREF, &devARef);
				d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &devATest);
			}
			dbglog("[VehGlass2] frame=%u tex='%s' surf=%d glass=%d light=%d head=%d tail=%d "
			       "matA=%d hasA=%d opacity=%.2f zeroA=%d TAC=%s | dev blend=%lu src=%lu dst=%lu "
			       "atest=%lu afunc=%lu aref=%lu sphere=%d",
			       RWSRCGLOBAL(renderFrame), texName ? texName : "", surfType,
			       isGlassMesh ? 1 : 0, isLightMesh ? 1 : 0, isHeadlight ? 1 : 0, isTaillight ? 1 : 0,
			       material->color.alpha, hasAlpha ? 1 : 0, opacity, zeroAlpha ? 1 : 0,
			       vehAlphaClassName(tacCls),
			       (unsigned long)devBlend, (unsigned long)devSrc, (unsigned long)devDst,
			       (unsigned long)devATest, (unsigned long)devAFunc, (unsigned long)devARef,
			       gRenderingSpheremap ? 1 : 0);
		}

		bool glassVsOk = vehDedupeVS(&vehDedupe, vehiclePBRVS, "glass_vs");
		vehDedupePS(&vehDedupe, Glass_Vehicle, "glass_ps");
		if(isLightMesh)
			vehiclePipe_logLightState(material, isHeadlight, isTaillight,
			                          hasAlpha ? 1 : 0, (void*)Glass_Vehicle);
		// No quarter-res depth prepass for glass/light meshes: this path
		// always forces blending (the light branch is additive, regular glass
		// blends by design), so it is never an opaque receiver - the building
		// analogue is the blended case the report flags (F4). Writing a pane's
		// depth would occlude the interior behind it in the SSAO/shadow depth.
		// L3 device bundle actually applied to THIS draw (after the forces
		// above) — the [Glass] receipt prints it next to the restored flag.
		vehGlassAlphaReadDevice(&glassDuring);

		if(glassVsOk)
			D3D9Render(resEntryHeader, instancedData);
		} __finally {
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)zwrite);
			ZState_Restore(&zEntry, "veh_glass");
			// Exact saved-bundle hand-back (rw cache + driver + device) +
			// bounded [Glass] receipt; vehicle_glass.cpp owns both.
			vehGlassHandBack(&glassSaved, &glassDuring,
			                 isLightMesh ? "light" : "glass", texName);
		}
		continue;
	}

	// ================================================================
	// RUBBER PATH — tires
	// ================================================================
	if(isTireMesh && Rubber_Vehicle_Modern && vehiclePBRVS){
		float tireRough, tireRefl, tireTR, tireTG, tireTB;
		VehShaders_GetTireProps(modelIndex, &tireRough, &tireRefl, &tireTR, &tireTG, &tireTB);

		vehUploadMatCol(flags, material, REG_matCol);
		// sRGB→linear for rubber (same as opaque paint path)
		RwRGBAReal rubberMatColRGBA;
		RwRGBA rubberMatColSrc = vehEffectiveMatColor(material);
		if(flags & rpGEOMETRYMODULATEMATERIALCOLOR){
			RwRGBARealFromRwRGBA(&rubberMatColRGBA, &rubberMatColSrc);
			rubberMatColRGBA.red   = powf(rubberMatColRGBA.red,   2.2f);
			rubberMatColRGBA.green = powf(rubberMatColRGBA.green, 2.2f);
			rubberMatColRGBA.blue  = powf(rubberMatColRGBA.blue,  2.2f);
			RwD3D9SetPixelShaderConstant(REG_matCol, &rubberMatColRGBA, 1);
		}else{
			// Mirror of the opaque path (:2330): main_rubber reads matCol.rgb
			// (VehiclePBR_Modern.hlsl:1168), so leaving PS c19 unwritten
			// tints the tire with whatever the previous mesh uploaded.
			rubberMatColRGBA = { 1.0f, 1.0f, 1.0f, 1.0f };
			RwD3D9SetPixelShaderConstant(REG_matCol, &rubberMatColRGBA, 1);
		}
		surfProps.ambient = vehFiniteOr0(material->surfaceProps.ambient);
		surfProps.specular = 0.0f; // C1: rubber path has no spec term (stale-mesh guard)
		surfProps.diffuse = vehFiniteOr0(material->surfaceProps.diffuse);
		RwD3D9SetVertexShaderConstant(REG_surfProps, &surfProps, 1);
		RwD3D9SetPixelShaderConstant(0, &surfProps, 1);
		float zero[4] = {0,0,0,0};
		RwD3D9SetVertexShaderConstant(21, zero, 1);

		// Compute wear and dirt from vehicle era (pre-baked per-era defaults)
		float wearFactor = 0.0f;
		float dirtLevel = 0.0f;
		int era = GetVehicleEraByID(modelIndex);
		if(era < 0 || era > 3) era = 1;
		// Pre-80 and utility vehicles get base wear and dirt
		wearFactor = (era == 0) ? 0.5f : (era == 3 ? 0.4f : (era == 1 ? 0.2f : 0.05f));
		dirtLevel = (era == 3) ? 0.5f : (era == 0 ? 0.3f : 0.1f);

		// Rubber c22/c23 via pipeUploadPBR (single source of truth for register layout).
		// main_rubber reads the same registers as pbrParams/paintNoise but with
		// tire semantics: c22 = {roughness, F0, tintR, tintG},
		// c23 = {tintB, dirtLevel, wearFactor, 0} (VehiclePBR_Modern.hlsl:656+).
		// Family switch invalidates the glass/paint tuple first.
		vehPBRConstFamilyEnter(&vehDedupe, &vehConstFamily, VEH_CONST_FAMILY_RUBBER);
		vehDedupePBR(&vehDedupe, tireRough, tireRefl, tireTR, tireTG,
		             tireTB, dirtLevel, wearFactor);

		// main_rubber consumes the same shared per-vehicle state as the opaque
		// path: c46 (layer bitmask via LF(4)), s3 (iblTex), c24 (ambientColor)
		// and the Forward+ cluster block (c45/c48-c111 + s5 tile texture).
		// Mirror the opaque branch uploads so tires don't read stale/undefined
		// D3D9 state. Order follows the opaque path: c46 -> s3 -> Forward+ -> c24.
		extern IDirect3DTexture9 *g_iblTex;
		IDirect3DDevice9 *dev = d3d9device;

		// c46.x = PBR layer bitmask — modular layer toggles (config->vehPBRLayers)
		// c46.y = iblTex availability: 1 when s3 is bound (g_iblTex non-NULL),
		// 0 when it is not. VehiclePBR_Modern gates every s3 (iblTex) term on
		// LF(4) * layerCfg.y so an unbound stage can never contribute.
		// c46.z = 0: main_rubber has no env-cube consumer (BP cube is PBR paint/glass only). .w stays 0.
		{
			// Resolver layer mask (style preset wins over config for ps2/xbox/vc/sa_classic; MODERN = config->vehPBRLayers).
			float layerCfg[4] = { (float)vp.layers, (!isIndoor && g_iblTex) ? 1.0f : 0.0f, 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(46, layerCfg, 1);
			// F1 (perf-verify): main_rubber writes c46.z=0 (no env cube), which
			// clobbers the opaque per-atomic value - the next opaque mesh must
			// re-assert c46 (and c28 for symmetry) instead of skipping.
			sharedConstsClobbered = true;
		}

		// IBL on stage 3 (raw D3D9 — no RW wrapper) + cloud shadow (c4)
		if(dev && g_iblTex){
			dev->SetTexture(3, isIndoor ? NULL : g_iblTex);
			vehForceEnvSampler(dev, 3, true);
			extern float cloudAnimTimer;
			float cloudShadow[4] = { 0.0f, vehFiniteOr0(cloudAnimTimer * 0.01f), 1.0f, 0.0f };
			extern RpLight *&pDirect;
			if(pDirect){
				RwFrame *sunFrame = RpLightGetFrame(pDirect);
				if(sunFrame){
					RwMatrix *sunLTM = RwFrameGetLTM(sunFrame);
					if(sunLTM){
						cloudShadow[0] = sunLTM->at.x;
						cloudShadow[1] = sunLTM->at.y;
						cloudShadow[2] = sunLTM->at.z;
					}
				}
			}
			RwD3D9SetPixelShaderConstant(4, cloudShadow, 1);
		}else if(dev){
			dev->SetTexture(3, NULL);
		}

		// Forward+ clustered point lights: bind the tile index texture (s5) and
		// upload c45/c48-c111 — main_rubber reads all of these for street lights.
		// vehicle-lamp-lighting: the vehicle paths publish the SAME light list
		// in the vehicle encoding (rgb*gain) so a street lamp / traffic signal
		// that lights the scene also lights the tyre. Buildings keep gain 1.
		ForwardPlus_SetConstantsGain(VEH_CLUSTER_LAMP_GAIN);

		// Object ambient from timecycle (PS c24) — same source as the opaque path.
		{
			RwRGBAReal tcAmbient = GetTimecycleAmbientPBR();
			float ambientPS[4] = { tcAmbient.red, tcAmbient.green, tcAmbient.blue, 0.0f };
			RwD3D9SetPixelShaderConstant(24, ambientPS, 1);
		}

		// ---- texture-alpha policy for the rubber draw -------------------
		// main_rubber outputs diff.a as the pixel alpha
		// (VehiclePBR_Modern.hlsl:1240), but this draw's blend/alpha-test
		// state used to come from material/vertex alpha only (the per-mesh
		// decision at the top of the loop). A FADED wheel texture then drew
		// opaque (its alpha ignored -> the sky sheen and the diffuse cover
		// the transparent texels: the flat oval) and a CUTOUT one trusted
		// whatever alpha test the previous pass left. Same TAC reconcile as
		// the opaque path below; the verdict is the shared cached classifier.
		int tacCls = TAC_UNKNOWN;
		if(config && config->texAlphaClassify && material->texture && material->texture->raster)
			tacCls = vehClassifyTextureAlpha(material->texture);
		const bool matPaintMarker = (material->color.alpha == 16);
		const bool matTranslucent = (material->color.alpha != 255 && !matPaintMarker);
		int rubberBlend = (instancedData->vertexAlpha != 0) || matTranslucent;
		if(tacCls == TAC_FADED) rubberBlend = 1;
		else if(tacCls == TAC_OPAQUE || tacCls == TAC_CUTOUT) rubberBlend = 0;
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(rubberBlend ? TRUE : FALSE));
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, rubberBlend ? TRUE : FALSE);
		if(dev)
			dev->SetRenderState(D3DRS_ALPHABLENDENABLE, rubberBlend ? TRUE : FALSE);
		int savedAFunc = 0, savedARef = 0;
		DWORD savedATest = TRUE;
		bool alphaTestForced = false;
		if(tacCls == TAC_CUTOUT || tacCls == TAC_OPAQUE){
			RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &savedAFunc);
			RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &savedARef);
			RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &savedATest);
			alphaTestForced = true;
			if(tacCls == TAC_CUTOUT){
				// Resolver: wheel alpha clip reference (vehWheelClipAlpha slider /
				// style preset; MODERN default 96 = 0x60 = the old literal).
				const RwUInt32 wheelRef = (RwUInt32)vp.wheelClipRef;
				RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONGREATER);
				RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)wheelRef);
				RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
				RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_GREATER);
				RwD3D9SetRenderState(D3DRS_ALPHAREF, wheelRef);
				if(dev){
					dev->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
					dev->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
					dev->SetRenderState(D3DRS_ALPHAREF, wheelRef);
				}
			}else{
				RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
				RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_ALWAYS);
				if(dev)
					dev->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
			}
		}

		bool rubberVsOk = vehDedupeVS(&vehDedupe, vehiclePBRVS, "rubber_vs");
		void *rubberPs = vehDedupePS(&vehDedupe, Rubber_Vehicle_Modern, "rubber_ps");
		{
			float wheelC22[4] = { tireRough, tireRefl, tireTR, tireTG };
			float wheelC23[3] = { tireTB, dirtLevel, wearFactor };
			// ONE [Veh] receipt for the rubber/wheel route (class + clip ref).
			Veh_Receipt(vp, "rubber", renderingWheel ? "wheel" : "tire", texName, 0, 0);
			vehWheelSpecReceipt("rubber", material->texture, rubberMatColRGBA,
			                    rubberMatColSrc, wheelC22, wheelC23, NULL,
			                    (dev && g_iblTex && !isIndoor) ? (const void*)g_iblTex : NULL,
			                    isIndoor ? 1 : 0, rubberPs, vehiclePBRVS,
			                    hasAlpha ? 1 : 0, renderingWheel);
		}
		// Quarter-res depth prepass batched per-atomic before the main mesh
		// loop (plan #2): one Begin/End bracket per atomic, not per mesh.
		if(rubberVsOk)
			D3D9Render(resEntryHeader, instancedData);
		if(alphaTestForced){
			RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)savedAFunc);
			RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)savedARef);
			RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)savedAFunc));
			RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)savedARef);
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, savedATest);
			if(dev){
				dev->SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)savedAFunc));
				dev->SetRenderState(D3DRS_ALPHAREF, (RwUInt32)savedARef);
				dev->SetRenderState(D3DRS_ALPHATESTENABLE, savedATest);
			}
		}
		continue;
	}

		// ================================================================
		// OPAQUE PBR PATH — paint type system via bridge
		// ================================================================

		if(!vehiclePBRVS || !VehiclePBR_Modern){
			// Silent-failure fix: this used to fall through to a BLIND
			// D3D9Render() with whatever VS/PS happened to be bound last —
			// a stale shader from an earlier mesh/pipeline producing
			// garbage, and its warning was gated behind vehLogThisFrame
			// (once per 3600 frames), i.e. effectively silent. A missing
			// shader handle means CreateShaders failed; there is no valid
			// draw to fall back to inside this cb (the legacy PS2/PC/leeds
			// cbs are separate entry points, not reachable per-mesh), so
			// SKIP the mesh and say so on a throttled tag.
			if(dbglog_throttle("VehPBRShaderMissing"))
				dbglog("[VehiclePBR] SKIP mesh: VS=%p PS=%p (shader creation failed)",
				       vehiclePBRVS, VehiclePBR_Modern);
			continue;
		}

		fxParams.shininess = 0.0f;
		surfProps.specular = 0.0f;
		// Part A2/B: RAW env shininess captured BEFORE the ×8×mult shaping and
		// before the glossiness fallback — the chrome threshold and (default 1)
		// shaped-math identity both need the un-mutated carcols value.
		float rawShininess = 0.0f;
		if(!noFx){
			materialFlags = *(RwUInt32*)&material->surfaceProps.specular;
			hasEnv1 = !!(materialFlags & 1);
			hasEnv2 = !!(materialFlags & 2);
			hasSpec = !!(materialFlags & 4) && !renderingWheel;
			if(RpMatFXMaterialGetEffects(material) != rpMATFXEFFECTENVMAP){
				hasEnv1 = false;
				hasEnv2 = false;
				hasSpec = false;
			}

			if(hasEnv1 || hasEnv2){
				envData = (CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0)
					? *GETENVMAP(material) : NULL;
				// Plugin datum can be NULL even when the flag bit is set.
				if(!envData){
					hasEnv1 = false;
					hasEnv2 = false;
				}
			}
			if(hasEnv1 || hasEnv2){
				rawShininess = envData->GetShininess();
				fxParams.shininess = vehFiniteOr0(rawShininess * 8.0f);
				// Part A2: envShininessMult now drives ALL paths (raw + fallback
				// below), not just this branch — that's why the slider "didn't
				// seem to work". Shaped response: identity at m<=1 (exact old
				// parity for defaults/attenuation), log-compressed above 1 so
				// m=10 → ~2.15× instead of a 10× blowout. Threshold/chrome logic
				// uses rawShininess, never this shaped value.
				float m = refl.envShininessMult;
				float shaped = (m <= 1.0f) ? m : (1.0f + logf(m) * 0.5f);
				fxParams.shininess *= shaped;
			}

			if(hasSpec){
				specData = (CCustomCarEnvMapPipeline__ms_specularMapPluginOffset > 0)
					? *GETSPECMAP(material) : NULL;
				if(!specData){
					hasSpec = false;
				}else{
					surfProps.specular = specData->specularity;
					surfProps.specular *= 3.0f;
					// Part A3 (semantics note): PS main() never reads surfProps.y
					// (c0 = {ambient, spec-unread, diffuse, prelit} after the C1
					// struct reorder), so this mult was DEAD in the PS. Real spec
					// scaling now rides PS c44.y at the specTotal combine
					// (VehiclePBR_Modern :383). Keep the surfProps scale for the
					// (currently unused) VS path + VS uploads.
					surfProps.specular *= refl.envSpecularityMult;
				}
			}
		}

		vehUploadMatCol(flags, material, REG_matCol);
		// PS c19 = matCol — vehicle PBR main() uses matCol.rgb for baseColor/paintTint
		// pipeUploadMatCol only sets VS constant; PS needs it too
		RwRGBAReal matColRGBA;
		RwRGBA matColSrc = vehEffectiveMatColor(material);
		if(flags & rpGEOMETRYMODULATEMATERIALCOLOR){
			RwRGBARealFromRwRGBA(&matColRGBA, &matColSrc);
			// sRGB→linear: carcols colors are gamma-encoded, PBR needs linear
			matColRGBA.red   = powf(matColRGBA.red,   2.2f);
			matColRGBA.green = powf(matColRGBA.green, 2.2f);
			matColRGBA.blue  = powf(matColRGBA.blue,  2.2f);
			RwD3D9SetPixelShaderConstant(REG_matCol, &matColRGBA, 1);
		}else{
			matColRGBA = { 1.0f, 1.0f, 1.0f, 1.0f };
			RwD3D9SetPixelShaderConstant(REG_matCol, &matColRGBA, 1);
		}
		// ---- cabin tint floor (root-cause fix #3, docs/reports/vehicle-cabin-dark.md)
		// SA cabin materials carry a near-black material colour: runtime
		// [VehBlack] copcarla92interior128 matCol=(0.00,0.00,0.00) base=0.003
		// (~0.07 gamma), vehicledash32 matCol=(0.00,0.00,0.00) base=0.000.
		// The PBR base layer is texture * matCol(linear) * light, so that tint
		// crushes the cabin texture to ~0.3 % linear = near-black, while the
		// same texture on a body panel (matCol 1.0) is fully lit - the cabin is
		// the only surface class that carries this byte. It is dark plastic,
		// not a lighting signal: lift a near-black CABIN tint to neutral white
		// so the texture (which already carries the cabin's grey) owns the
		// colour. Only cabin-named meshes are touched, so the exterior/night
		// look is byte-identical.
		const bool cabinMesh = vehNameIsCabin(texName);
		bool cabinTintLifted = false;
		if(cabinMesh){
			const float cabinTintMax = max(matColRGBA.red, max(matColRGBA.green, matColRGBA.blue));
			// Resolver cabinLight threshold (vehCabinLight slider / style preset;
			// MODERN default 0.05 = the old literal -> bit-identical).
			if(!(cabinTintMax >= vp.cabinLight)){	// near-black or NaN -> texture owns colour
				cabinTintLifted = true;
				matColRGBA.red = 1.0f; matColRGBA.green = 1.0f; matColRGBA.blue = 1.0f;
				matColRGBA.alpha = 1.0f;
				RwD3D9SetPixelShaderConstant(REG_matCol, &matColRGBA, 1);
				RwD3D9SetVertexShaderConstant(REG_matCol, &matColRGBA, 1);
			}
		}
		surfProps.ambient = vehFiniteOr0(material->surfaceProps.ambient);
		surfProps.diffuse = vehFiniteOr0(material->surfaceProps.diffuse);
		// VS c20 only: VehiclePBR_Modern retired PS c0 (surfProps), so the old
		// PS mirror was dead.
		RwD3D9SetVertexShaderConstant(REG_surfProps, &surfProps, 1);

		// Paint type selection via bridge (deterministic per model)
		unsigned int paintHash = modelIndex * 2654435761u;
		int paintType = VehShaders_SelectPaintType(modelIndex, paintHash);

		// CryEngine-style: specular/glossiness (NOT metallic/roughness)
		float specular, glossiness, specularTintR, specularTintG, specularTintB;
		float noiseScale, edgeBlend;
		VehShaders_GetPaintPBR(paintType, &specular, &glossiness, &specularTintR, &specularTintG, &specularTintB, &noiseScale, &edgeBlend);
		// [CopPaint] receipt inputs: the paintTable row exactly as returned,
		// before the shininess shaping and the BRDF/chrome overrides below
		// mutate the working copy.
		const float paintRowSpec = specular, paintRowGloss = glossiness;
		const float paintRowTintR = specularTintR, paintRowTintG = specularTintG, paintRowTintB = specularTintB;
		const float paintRowNoise = noiseScale, paintRowEdge = edgeBlend;

		// Derive carcols shininess from paint glossiness when the material has no
		// MatFX env-map flag — true for MOST GTA SA vehicle paint. Without this
		// the PS carcolsShine collapses to 0 and reflections go invisible.
		// (Plan: docs/superpowers/plans/2026-09-08-vehicle-reflection-fix.md —
		// this fallback was specified but never applied.)
		// Part A2: the mult now applies to the fallback path too (previously the
		// slider only bit the hasEnv branch — the common paint case).
		if(fxParams.shininess < 0.01f){
			fxParams.shininess = glossiness;
			float m = refl.envShininessMult;
			float shaped = (m <= 1.0f) ? m : (1.0f + logf(m) * 0.5f);
			fxParams.shininess *= shaped;
		}
		// Part A2: clamp shininess ≤1 when shaped ≤1 for exact old parity
		// (PS :237 previously saturate'd everything anyway); allow >1 when
		// the user pushes envShininessMult above 1 (widened to min(w,4) in PS).
		if(!(fxParams.shininess >= 0.0f))
			fxParams.shininess = 0.0f;
		if(fxParams.shininess > 1.0f && refl.envShininessMult <= 1.0f)
			fxParams.shininess = 1.0f;
		if(fxParams.shininess > 4.0f)
			fxParams.shininess = 4.0f;

		// Per-mesh variation from material data
		if(fxParams.shininess > 0.2f){
			glossiness = min(glossiness + fxParams.shininess * 0.1f, 0.95f);
			specular = min(specular + fxParams.shininess * 0.1f, 1.0f);
		}

		// Single fxParams upload, after the shininess shaping/clamps above:
		// VS c21 and PS c1 both read this final value (an earlier upload in
		// this block carried shininess=0 for most paint materials).
		RwD3D9SetVertexShaderConstant(21, &fxParams, 1);
		RwD3D9SetPixelShaderConstant(1, &fxParams, 1);

		// ================================================================
		// Unified BRDF: blend paint with per-material surface type
		// Chrome, rubber, plastic, carbon, leather, dirt all get their
		// own BRDF from the unified library
		// ================================================================
		// surfType was classified once at the top of the mesh loop.
		// Interior/cabin textures are not car paint. The shared name table has
		// no "interior" needle (only "plastic_interior"), so a cabin texture
		// like copcarla92interior128 falls through to CAR_BODY and inherits the
		// body clearcoat row: runtime [VehPaint] on the LSPD cabin showed
		// c22=(0.95,0.15,...) and the env/IBL mirroring the sky as flat tan
		// patches with sharp blocky street content. Route interior-named
		// textures into the same demotion the interior classes below get.
		// Broadened to the shared cabin predicate (vehNameIsCabin): "interior"
		// alone missed the dash/seat/carpet/console textures (vehicledash32,
		// copcarla seats), which fell through to CAR_BODY and got the body
		// clearcoat + env mirror on a cabin surface. Same predicate as the
		// glass veto and the alpha policy (docs/reports/vehicle-cabin-dark.md).
		if(vehNameIsCabin(texName))
			surfType = SURFACE_CAR_PLASTIC;
		// Interior materials: make matte by default so they don't clash with reflections
		if(surfType == SURFACE_CAR_PLASTIC || surfType == SURFACE_CAR_LEATHER || surfType == SURFACE_CAR_FABRIC)
			surfType = SURFACE_CAR_MATTE;
		// Unpainted trim (copcarla/taxi wheel arches, pillars, bezels, bumper
		// trim): docs/reports/cop-vs-taxi.md proves those DFF materials are
		// literal white (W:generic[ENS]/[ES], no carcols paint marker) over
		// vehiclegeneric256, and the mod's real body panels carry the P1/P2
		// paint markers. Only a BODY paint marker is car paint; a near-white
		// non-marker opaque body material is texture-coloured trim that
		// vanilla renders as white * texture with only its own env shininess
		// (rawShine 0..0.086). The PBR body row instead gave it clearcoat
		// paint + envEff 1.0 + IBL sky -> pale cyan/cream patches. Route it to
		// the matte non-paint BRDF (envEff is zeroed below).
		const int origSurfType = surfType;
		bool bodyPaintMarker = false;
		if(flags & rpGEOMETRYMODULATEMATERIALCOLOR){
			const unsigned int rawRgb = (unsigned int)material->color.red |
				((unsigned int)material->color.green << 8) |
				((unsigned int)material->color.blue << 16);
			int pmIdx = -1;
			VehShaders_ClassifyPaintMarker(rawRgb, &pmIdx);
			bodyPaintMarker = (pmIdx >= 0);
		}
		bool unpaintedBodyTrim = false;
		// Chrome must be decided BEFORE the trim demotion steals the BODY
		// class: the threshold promotion below only ever sees
		// SURFACE_CAR_BODY, so demoting first made it unreachable for
		// exactly its target - untextured chrome trim with a high MatFX env
		// shininess (@39@: door handles / window surrounds / side trim
		// rendered dull grey-brown with zero mirror).
		const bool chromeShiny = refl.chromeThreshold > 0.0f && !noFx &&
			(hasEnv1 || hasEnv2) && rawShininess >= refl.chromeThreshold;
		if(surfType == SURFACE_CAR_BODY && !bodyPaintMarker &&
		   material->color.alpha == 255 && !chromeShiny){
			const int cr = (int)material->color.red;
			const int cg = (int)material->color.green;
			const int cb = (int)material->color.blue;
			const int lo = min(cr, min(cg, cb));
			// Resolver matteThreshold (vehMatteThreshold slider / style preset;
			// MODERN default 224 = the old literal -> bit-identical).
			if(!(flags & rpGEOMETRYMODULATEMATERIALCOLOR) || lo >= vp.matteThreshold){
				unpaintedBodyTrim = true;
				// Wheel-atomic trim (hub/wheel-cover plates textured with the
				// shared body texture, e.g. vehiclegeneric256 on wheel=1
				// draws) is alloy, not cabin matte: give it the WHEEL BRDF
				// (gloss/spec highlights read as a metal plate instead of a
				// dead flat one, docs/reports/fixA-vehicle-pipeline.md
				// "Wire hub caps alpha"). envEff stays zeroed below - the
				// pale-blue sky wash on hubs is the @30@/@43@ complaint.
				surfType = renderingWheel ? SURFACE_CAR_WHEEL : SURFACE_CAR_MATTE;
			}
		}
		// Wheel-atomic rim/hub meshes that reach the main PBR path are not
		// tires (tires take the rubber path and return earlier). They should
		// read as metal (WHEEL BRDF + metallicness) rather than body paint when
		// no explicit chrome promotion applies. Keeps chrome promotion below.
		if(renderingWheel && !isTireMesh && surfType == SURFACE_CAR_BODY && !bodyPaintMarker)
			surfType = SURFACE_CAR_WHEEL;

		// Part C: chrome by atomic frame-name (bumper/trim/exhaust/...) OR
		// material specular bit 3. AFTER the interior→MATTE conversion (so a
		// "trim_*" frame beat matte — user's exact ask) and BEFORE the non-BODY
		// BRDF override below (single promotion path). vehAutoChrome checked
		// inside VehShaders_FrameNameIsChrome.
		// Chrome detection (docs/reports/vehicle-unification.md "Chrome
		// detection"): the frame-name keyword walk is an ORDINATION signal, not
		// a material property - it may promote only a material whose own class
		// is unpainted hardware (Veh_ChromeAllowed), never car paint (carcols
		// marker or paint-texture body), cabin, glass/lens, tire, dirt, rust,
		// carbon or a modulate-coloured body panel. One predicate, one owner.
		const bool frameNameChrome = VehShaders_FrameNameIsChrome(atomic);
		const bool frameChrome = frameNameChrome &&
			Veh_ChromeAllowed(surfType, texName, bodyPaintMarker, cabinMesh,
			                  unpaintedBodyTrim,
			                  (flags & rpGEOMETRYMODULATEMATERIALCOLOR) != 0);
		if(frameChrome)
			surfType = SURFACE_CAR_CHROME;
		if(surfType != SURFACE_CAR_BODY){
			// Non-paint surface: use unified BRDF
			const BRDFMaterial *matBRDF = GetBRDF(surfType);
			specular = matBRDF->specular;
			glossiness = matBRDF->glossiness;
			specularTintR = matBRDF->specularTintR;
			specularTintG = matBRDF->specularTintG;
			specularTintB = matBRDF->specularTintB;
		}

		// Optional chrome promotion: stock SA assigns a MatFX env map to ALL car
		// paint, so name-only classification misses untextured chrome trim. When
		// vehChromeEnvThreshold > 0, body materials whose env-map shininess is at
		// least that value are treated as chrome (mirror Fresnel + white tint).
		// Part B: compare RAW shininess (captured pre-×8×mult/pre-fallback) —
		// the old compare ran against the SHAPED value, so envShininessMult
		// silently scaled past (or shorted) the threshold (the "broken" part).
		bool chromePromoted = false;
		if(chromeShiny && surfType == SURFACE_CAR_BODY){
			surfType = SURFACE_CAR_CHROME;
			chromePromoted = true;
			const BRDFMaterial *chromeBRDF = GetBRDF(surfType);
			specular = chromeBRDF->specular;
			glossiness = chromeBRDF->glossiness;
			specularTintR = chromeBRDF->specularTintR;
			specularTintG = chromeBRDF->specularTintG;
			specularTintB = chromeBRDF->specularTintB;
		}
		// A chrome promotion (frame-name Part C above, or the threshold
		// promotion here) beats the unpainted-trim env zero: that demotion
		// exists to stop white non-marker trim reading as PAINT (pale
		// cyan/cream patches), not to strip resolved CHROME of its mirror.
		// Without this, frame-promoted chrome kept envEff = 0 below and
		// rendered DULL FLAT grey-brown with zero env (@39@).
		if(frameChrome || chromePromoted)
			unpaintedBodyTrim = false;

		// Non-paint rows (interior/plastic/leather/fabric demoted to MATTE,
		// frame-name chrome) must drive the env-shine register (c1.w) from
		// their OWN resolved glossiness. The paint-row shininess derivation
		// above ran BEFORE this override, so the [CopPaint] receipt showed
		// surf=174 (MATTE, c22 gloss=0.250) with env shine=0.90: the
		// "make matte so they don't clash with reflections" demotion never
		// reached the shader's Fresnel coverage (shineK = f(c1.w)).
		if(surfType != SURFACE_CAR_BODY){
			fxParams.shininess = vehFiniteOr0(glossiness);
			if(fxParams.shininess > 4.0f)
				fxParams.shininess = 4.0f;
			RwD3D9SetVertexShaderConstant(21, &fxParams, 1);
			RwD3D9SetPixelShaderConstant(1, &fxParams, 1);
		}

		// Metalness for the PS env-reflection path: chrome/wheel get a mirror
		// Fresnel F0 and neutral (white) reflection tint; paint stays dielectric.
		float metallicness = 0.0f;
		if(surfType == SURFACE_CAR_CHROME)     metallicness = refl.chromeMetallic; // Part B: config-driven, default 1.0
		else if(surfType == SURFACE_CAR_WHEEL) metallicness = 0.6f;

		// Part B: chrome parameter breakdown — F0/gloss ride the SAME pipeUploadPBR
		// site as the BRDF row (single fix-10 upload), overriding the row defaults
		// (brdfLibrary "Car Chrome" 0.56/0.90) with the config values.
		if(surfType == SURFACE_CAR_CHROME){
			specular  = refl.chromeF0;
			glossiness = refl.chromeGloss;
			// Resolver chromeRoughness multiplier (vehChromeRoughness slider /
			// style preset; MODERN 1.0 -> exact chromeGloss, branch not taken).
			if(vp.chromeRoughMult != 1.0f){
				glossiness = 1.0f - (1.0f - glossiness) * vp.chromeRoughMult;
				if(!(glossiness >= 0.0f)) glossiness = 0.0f;
				if(glossiness > 1.0f) glossiness = 1.0f;
			}
		}
		// ONE [Veh] correlation receipt (docs/reports/vehicle-unification.md):
		// change-gated on quantized params + route/class/tex pointer, 2 s
		// throttle, 96 lines/session. Legacy tokens stay untouched.
		Veh_Receipt(vp, "opaque", vehBrdfClassName(surfType), texName,
		            (surfType == SURFACE_CAR_CHROME) ? 1 : 0,
		            (surfType == SURFACE_CAR_CHROME) ? 1 : 0);

		// Unified PBR upload (c22/c23 layout defined in pipeUploadPBR)
		// c22 = {glossiness, specular, specTint, metallicness}
		// Metals use a neutral specular tint so F0 isn't paint-coloured.
		// Entering the PBR family invalidates a glass/rubber tuple, so a
		// paint mesh that follows a window/lens draw in the same atomic
		// always re-uploads its own c22/c23 instead of reusing the cache.
		vehPBRConstFamilyEnter(&vehDedupe, &vehConstFamily, VEH_CONST_FAMILY_PBR);
		// Resolver paint gloss gain (style preset; MODERN/identity 1.0 -> exact
		// glossiness as before). The shader saturates c22.x, so >1 is bounded.
		vehDedupePBR(&vehDedupe, glossiness * vp.glossGain, specular, specularTintR * (1.0f - metallicness), metallicness,
		             (float)renderingWheel, noiseScale, edgeBlend);

		// PBR textures via RW (not raw D3D9)
		// s0 = diffuse (already set above)
		// s1 = env map / reflection (RwTexture)
		// s2 = mask / reflection mask
		// s3 = IBL (raw D3D9)
		// s4 = normal buffer (raw D3D9 — no RW wrapper for IDirect3DTexture9*)
		extern IDirect3DTexture9 *g_iblTex;
		IDirect3DDevice9 *dev = d3d9device;

		// Env map on stage 1 (s1 = envMapTex in shader)
		// Guard: skip during sphere map render to avoid D3D9 feedback loop
		vehDedupeTexture(&vehDedupe, gRenderingSpheremap ? NULL : reflectionTex, 1);
		// s1 inherits sampler state (RW's SetTexture only pushes the raster):
		// force LINEAR min/mag/mip + CLAMP (the env render is CLAMP-authored;
		// EnvReflUV already saturates, a leftover WRAP from a previous pass
		// would fold the capture edge).
		vehForceEnvSampler(dev, 1, true);

		// BP cube env snapshot on stage 6 (s6 = envCubeTex in shader).
		// Bound only for modern vehicle PBR when a complete snapshot exists.
		// s1 stays bound as fallback; shader selects cube when c46.z==1.
		extern bool EnvCubeAvailable(void);
		extern IDirect3DCubeTexture9* EnvCubeGetSnapshot(void);
		extern int EnvCubeGetSize(void);
		IDirect3DCubeTexture9 *envCube = (!gRenderingSpheremap && !isIndoor && EnvCubeAvailable()) ? EnvCubeGetSnapshot() : NULL;
		// Bind s6 only when a cube snapshot exists (skip the bind and the
		// sampler states entirely when there is nothing to bind).
		// Hoisted: sampler states are uniform; texture bind deduped per atomic.
		if(envCube && dev){
			if(vehLastEnvCube != envCube){
				dev->SetTexture(6, envCube);
				vehLastEnvCube = envCube;
			}
			if(!vehS6SamplerSet){
				dev->SetSamplerState(6, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
				dev->SetSamplerState(6, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
				dev->SetSamplerState(6, D3DSAMP_MIPFILTER, D3DTEXF_POINT); // levels=1 snapshot
				dev->SetSamplerState(6, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
				dev->SetSamplerState(6, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
				dev->SetSamplerState(6, D3DSAMP_ADDRESSW, D3DTADDRESS_CLAMP);
				vehS6SamplerSet = true;
			}
		}

		// Reflection mask on stage 2 (RwTexture)
		vehDedupeTexture(&vehDedupe, CarPipe::reflectionMask, 2);
		// s2 (mask) inherits sampler state exactly like s1/s3 did: the last
		// writer of stage 2 can be a water/postfx pass that forces POINT/NONE,
		// and RW's per-stage texture cache makes a rebind of the same mask a
		// no-op (no sampler re-apply). The mask is a small texture multiplied
		// into the env sample, so a POINT filter here is a blocky source no
		// matter how clean s1/s3 are. Force LINEAR min/mag/mip + CLAMP
		// (EnvReflUV already saturates the UVs, so a WRAP leftover can only
		// fold the mask edge).
		vehForceEnvSampler(dev, 2, true);

		// IBL on stage 3 (raw D3D9 — no RW wrapper)
		// c3 = {envIntensity, glossiness, tanHalfFovX, tanHalfFovY} — .zw let the
		// PS project reflection vectors with the main camera's view window to
		// sample the perspective-rendered env map. .x is the env-reflection
		// strength knob (was the dead specular slot).
		// The load-time clamp wave in readIni hard-ranges vehEnvIntensity to
		// [0..0.4]; the shader treats 1.0 = default env-reflection strength.
		// The reflection profile owns the [0..0.4] -> [0..1] normalization
		// (envIntensityScale), so the slider max maps to the old default.
		// Resolver env gain (style preset; MODERN/identity 1.0 -> exact value).
		float envEff = refl.EnvIntensity() * vp.envGain;
		// Part B: chromeEnvBoost folds into the SAME c3.x upload (per-mesh,
		// inside this block) when the BRDF resolved to CHROME — no new
		// register, no second upload site.
		if(surfType == SURFACE_CAR_CHROME)
			envEff *= refl.chromeEnvBoost;
		// MATTE row (interiors/trim demoted above): keep a little roughness-
		// blurred signal but kill the sky-mirror coverage. Its row glossiness
		// is 0.25, so c3.x carries 0.25 of the paint env strength.
		if(surfType == SURFACE_CAR_MATTE)
			envEff *= glossiness;
		// Unpainted trim: no body-paint env reflection / sky mirror at all.
		// c3.x = 0 zeroes the composite (energy mode kScale=0; legacy mode
		// eScale=0), so the white texture stays neutral game-lit trim.
		if(unpaintedBodyTrim)
			envEff = 0.0f;
		{
			float tanX = 0.65f, tanY = 0.45f;
			if(Scene.camera){
				tanX = Scene.camera->viewWindow.x;
				tanY = Scene.camera->viewWindow.y;
				if(!(tanX > 1e-4f) || !vehFinite(tanX)) tanX = 0.65f;
				if(!(tanY > 1e-4f) || !vehFinite(tanY)) tanY = 0.45f;
			}
			float iblParams[4] = { envEff, glossiness, tanX, tanY };
			RwD3D9SetPixelShaderConstant(3, iblParams, 1);
		}
		// c46.x = PBR layer bitmask — modular layer toggles (config->vehPBRLayers)
		// c46.y = iblTex availability (1 = s3 bound, 0 = g_iblTex NULL); see the
		// rubber path above. c46.z = env cube snapshot bound on s6 (BP dynamic
		// cube); the PBR paint path consumes it (VehiclePBR_Modern main()).
		// Frame-constant -> once per atomic. F1 (perf-verify): also re-assert
		// after a glass/light/rubber mesh clobbered this register mid-atomic
		// (sharedConstsClobbered) - otherwise the next paint mesh would run
		// with c46.x=0, i.e. ALL PBR layers disabled.
		if(!opaqueConstsDone || sharedConstsClobbered){
			// Resolver layer mask (style preset wins over config for ps2/xbox/vc/sa_classic; MODERN = config->vehPBRLayers).
			float layerCfg[4] = { (float)vp.layers, (!isIndoor && g_iblTex) ? 1.0f : 0.0f, (envCube != NULL) ? 1.0f : 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(46, layerCfg, 1);
		}
		if(dev && g_iblTex){
			dev->SetTexture(3, isIndoor ? NULL : g_iblTex);
			vehForceEnvSampler(dev, 3, true);
			// Frame-constant (cloud timer + sun direction) -> once per atomic.
			if(!opaqueConstsDone){
				extern float cloudAnimTimer;
				float cloudShadow[4] = { 0.0f, vehFiniteOr0(cloudAnimTimer * 0.01f), 1.0f, 0.0f };
				extern RpLight *&pDirect;
				if(pDirect){
					RwFrame *sunFrame = RpLightGetFrame(pDirect);
					if(sunFrame){
						RwMatrix *sunLTM = RwFrameGetLTM(sunFrame);
						if(sunLTM){
							cloudShadow[0] = sunLTM->at.x;
							cloudShadow[1] = sunLTM->at.y;
							cloudShadow[2] = sunLTM->at.z;
						}
					}
				}
				RwD3D9SetPixelShaderConstant(4, cloudShadow, 1);
			}
		}else if(dev){
			dev->SetTexture(3, NULL);
		}

		// [VehBlack] near-black paint discriminator: the PS env reflection is
		// the product of c3.x (env intensity), c1.w (carcols shine), the s2
		// mask term and the s3 IBL layer gated by c46. When every one of those
		// final terms is ~0 the paint has nothing to gather and reads black
		// whatever c22/c23 carry. One throttled line at the upload site prints
		// the binds and the register pair, so a single run separates "unbound
		// texture" from "zero register".
		{
			bool envTexOn = (!gRenderingSpheremap && reflectionTex != NULL && reflectionTex->raster != NULL);
			bool maskOn = (refl.envMask > 0.0f && CarPipe::reflectionMask);
			bool iblOn = (dev && g_iblTex && !isIndoor);
			// bit4 is the IBL blend layer (skygfx.h vehPBRLayers docs;
			// VehiclePBR_Modern decodes it as LF(4)) - bit2 is sun/spec.
			bool iblLayer = (vp.layers & 16) != 0;
			float envTerm = envEff * fxParams.shininess * (envTexOn ? 1.0f : 0.0f);
			float maskTerm = maskOn ? refl.envMask : 0.0f;
			float iblTerm = (iblOn && iblLayer) ? 1.0f : 0.0f;
			// Base layer (bit0) is the term no env bound can replace:
			// layer1 = diffuse * IN.color * lB0. With bit0 off (or a black
			// paint colour) the body reads black however much env/IBL is
			// bound, and the env-only test below could never report it.
			bool baseOn = (vp.layers & 1) != 0;
			float baseTerm = baseOn ? max(matColRGBA.red,
				max(matColRGBA.green, matColRGBA.blue)) : 0.0f;
			// vehReceiptGate: first 8 discriminator hits, then on a
			// bind/layer/paint change after ~5 s, else a forced ~10 s
			// summary — the old 2 s dbglog_throttle re-printed this for
			// the whole run whenever a near-black paint was on screen.
			static vehReceiptGate s_blkGate = { 0, 0 };
			static const char *s_blkTex = NULL;
			static int s_blkSurf = -1, s_blkEnv = -1, s_blkMask = -1;
			static int s_blkIbl = -1, s_blkLayers = -1, s_blkBase = -1;
			const int blkLayers = (int)vp.layers;
			const bool blkChanged = (texName != s_blkTex || surfType != s_blkSurf
				|| (envTexOn ? 1 : 0) != s_blkEnv
				|| (maskOn ? 1 : 0) != s_blkMask
				|| (iblOn ? 1 : 0) != s_blkIbl
				|| blkLayers != s_blkLayers
				|| (baseOn ? 1 : 0) != s_blkBase);
			if(((envTerm < 0.01f && maskTerm < 0.01f && iblTerm < 0.01f) ||
			    baseTerm < 0.01f)
			   && s_blkGate.armed(blkChanged)){
				s_blkTex = texName;
				s_blkSurf = surfType;
				s_blkEnv = envTexOn ? 1 : 0;
				s_blkMask = maskOn ? 1 : 0;
				s_blkIbl = iblOn ? 1 : 0;
				s_blkLayers = blkLayers;
				s_blkBase = baseOn ? 1 : 0;
				dbglog("[VehBlack] frame=%u tex='%s' surf=%d s1=%p s3=%p "
				       "c22=(%.3f,%.3f,%.3f,%.3f) c23=(%.3f,%.3f,%.3f) "
				       "envEff=%.3f shine=%.3f mask=%d layers=%d ibl=%d base=%.3f matCol=(%.2f,%.2f,%.2f)",
				       RWSRCGLOBAL(renderFrame), texName ? texName : "", surfType,
				       envTexOn ? reflectionTex : NULL,
				       iblOn ? g_iblTex : NULL,
				       glossiness, specular, specularTintR * (1.0f - metallicness), metallicness,
				       (float)renderingWheel, noiseScale, edgeBlend,
				       envEff, fxParams.shininess, maskOn ? 1 : 0,
				       vp.layers, iblOn ? 1 : 0, baseTerm,
				       matColRGBA.red, matColRGBA.green, matColRGBA.blue);
			}
		}

		// Native-first: the normal buffer is no longer bound on s4 for PBR.
		// Its blend into world-space N was removed (view-space,
		// depth-reconstructed buffer tilts shading at silhouettes); SSAO and
		// PipeChain keep their own consumers. c24.w stays 0.
		float ambientPS[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

		// c29 = (screenW, screenH, 1/screenW, 1/screenH) — lets the PS convert
		// VPOS pixels to screen UV for sampling the half-res normal buffer.
		// Frame-constant (screen size / camera raster) -> once per atomic.
		// Use the trusted screen cache first (RF7, mirror buildingPipe):
		// during the env capture camRas is the env target and its dims would
		// skew every normal-buffer UV; the live read is only a first-frame
		// fallback before the cache exists.
		if(!opaqueConstsDone){
			if(screenKnown){
				float sw = (float)scrW, sh = (float)scrH;
				float screenP[4] = { sw, sh, 1.0f/max(sw, 1e-7f), 1.0f/max(sh, 1e-7f) };
				RwD3D9SetPixelShaderConstant(29, screenP, 1);
			}else if(camRas){
				float sw = (float)camRas->width, sh = (float)camRas->height;
				float screenP[4] = { sw, sh, 1.0f/max(sw, 1e-7f), 1.0f/max(sh, 1e-7f) };
				RwD3D9SetPixelShaderConstant(29, screenP, 1);
			}
		}

		// Forward+ clustered point lights: bind the tile index texture (s5) and
		// its POINT/CLAMP sampler. Lights arrive as PS constants c48-c111.
		// vehicle-lamp-lighting: vehicle encoding (rgb*gain) - the parity law:
		// every light that lights the road/scene lights the car paint + its
		// specular through the same ClusterResolve2/ClusterDiffuse path.
		ForwardPlus_SetConstantsGain(VEH_CLUSTER_LAMP_GAIN);

		// Object ambient from timecycle (PS c24) — use the same ambient as the
		// building PBR pipe (GetTimecycleAmbient), which is the proven working
		// path. Previously used ambientObjR/G/B which are the game's separate
		// object ambient values — typically much lower than the world ambient,
		// causing vehicles to render as near-black silhouettes in PBR mode.
		// Frame-constant (timecycle ambient + normal-buffer flag) -> once per atomic.
		// F1 (perf-verify): ambientPS is read by the [VehPaint] and [VehiclePBR]
		// MESH receipts on EVERY mesh, but the c24 upload is hoisted. Fill the
		// receipt values unconditionally (cheap timecycle read) and upload only
		// on the first opaque mesh - no mid-loop path zeroes c24 (the rubber
		// path uploads the same value per tire mesh), so no re-assert is needed.
		{
			RwRGBAReal tcAmbient = GetTimecycleAmbientPBR();
			ambientPS[0] = tcAmbient.red;
			ambientPS[1] = tcAmbient.green;
			ambientPS[2] = tcAmbient.blue;
			if(!opaqueConstsDone)
				RwD3D9SetPixelShaderConstant(24, ambientPS, 1);
		}

		// Universal dynamic-sky ambient weight (PS c20) — shared with the building path.
		// .y/.z/.w carry the reflection-model toggles this cb is the only writer
		// of (see the c20 note in VehiclePBR_Modern.hlsl):
		//   y = vehEnvFallback   z = WetRoads (0 when vehWetEnv is off)
		//   w = vehEnvMask, and only when the TXD actually loaded — the PS
		//       samples maskTex (s2) behind this flag, so a missing mask must
		//       read as "off" rather than multiply by an unbound sampler.
		if(!opaqueConstsDone){
			// Resolver wet gain (style preset: ps2 0 = dry, xbox 0.6, sa 0.5,
			// vc 0.25, modern 1.0 = exact config->vehWetEnv behaviour).
			float iblAmbient[4] = {
				isIndoor ? 0.0f : refl.iblAmbientWeight,
				refl.envFallback,
				vehWetClamp((refl.wetEnv > 0.0f ? CWeather__WetRoads : 0.0f) * vp.wetGain),
				(refl.envMask > 0.0f && CarPipe::reflectionMask) ? 1.0f : 0.0f
			};
			RwD3D9SetPixelShaderConstant(20, iblAmbient, 1);
		}

		// PS light constants (c5-c18): sun color/direction + 6 extra directional lights
		// The VS uploads these to VS registers via uploadLights(), but the PS has its
		// own independent constant registers. Without these, directCol (c5) and
		// directDir (c12) are stale/zero → no specular highlights and wrong L vector.
		// Frame-constant -> the per-atomic upload at cb entry already filled the
		// frame cache, so this second copy is now a cache hit (was 14 uploads/mesh).
		if(!opaqueConstsDone){
			float fp[16];
			int fn = pbrLightFingerprint(fp);
			if(NumExtraDirLightsInWorld > 0 ||
			   !pbrConstReuse(PBRC_LIGHTS_PS, pbrFrame, pDirect, NumExtraDirLightsInWorld, fp, fn)){
				extern RpLight *&pDirect;
				// legacyFaithful (V2): atomics-gated PS sun upload (see above).
				if(vehLegacyFaithful())
					pipeUploadLightColorPS(pDirect, REG_directCol);
				else
					pipeUploadLightColorForcePS(pDirect, REG_directCol);
				pipeUploadLightDirectionForcePS(pDirect, REG_directDir);
				for(int i = 0; i < 6; i++){
					// Array entries can be NULL (same guard as neo_render.cpp:170);
					// RpLightGetType dereferences the light.
					RpLight *extra = pExtraDirectionals ? pExtraDirectionals[i] : NULL;
					if(i < NumExtraDirLightsInWorld && extra && RpLightGetType(extra) == rpLIGHTDIRECTIONAL){
						pipeUploadLightColorPS(extra, REG_directCol+i+1);
						pipeUploadLightDirectionPS(extra, REG_directDir+i+1);
					}else{
						pipeUploadZeroPS(REG_directCol+i+1);
						pipeUploadZeroPS(REG_directDir+i+1);
					}
				}
			}
		}

		// View matrix rotation for sphere map UV computation (PS c25-c27)
		// The sphere map is rendered from the camera's viewpoint, so reflection
		// vectors must be in view space for correct UV mapping.
		// Camera-dependent -> cached per camera (same block uploaded at cb entry).
		// Per-mesh GetTransform+build skipped after first opaque mesh (opaqueConstsDone).
		if(!opaqueConstsDone){
			D3DMATRIX viewMat;
			RwD3D9GetTransform(D3DTS_VIEW, &viewMat);
			float viewRot[12] = {
			viewMat._11, viewMat._21, viewMat._31, 0.0f,
			viewMat._12, viewMat._22, viewMat._32, 0.0f,
			viewMat._13, viewMat._23, viewMat._33, 0.0f };
			if(!pbrConstReuse(PBRC_VIEWROT_PS, pbrFrame, pbrCamera, 0, viewRot, 12))
				RwD3D9SetPixelShaderConstant(25, viewRot, 3);
		}

		// Sky color for env reflection (PS c28)
		// Upward-facing surfaces on the car reflect the sky from the sphere map.
		// Frame-constant (timecycle sky top) -> once per atomic. F1 (perf-verify):
		// glass writes its own c28 (fillSky) and light meshes write an explicit
		// zero, so re-assert after such a mesh ran mid-atomic - otherwise the
		// next paint mesh reflects a zeroed/stale sky.
		if(!opaqueConstsDone || sharedConstsClobbered){
			float skyP[4] = {
				CTimeCycle__m_CurrentColours.skyTopR / 255.0f,
				CTimeCycle__m_CurrentColours.skyTopG / 255.0f,
				CTimeCycle__m_CurrentColours.skyTopB / 255.0f,
				refl.skyReflect  // skyReflectStrength — how much sky tints upward reflections
			};
			RwD3D9SetPixelShaderConstant(28, skyP, 1);
			skyPaint[0] = skyP[0];
			skyPaint[1] = skyP[1];
			skyPaint[2] = skyP[2];
			skyPaint[3] = skyP[3];
		}
		opaqueConstsDone = true;
		// F1: c46/c28 were just re-asserted for this mesh (both upload blocks
		// ran above because the flag was still set on the post-clobber path);
		// a later glass/light/rubber write in this atomic sets it again.
		sharedConstsClobbered = false;

		// [VehRefl] bounded receipt (first 8 MAIN-PASS draws + on change).
		// ROOT CAUSE of the old "envBound=0 despite envWeight=1.0" evidence:
		// this callback ALSO runs inside the sphere-map env capture, where
		// gRenderingSpheremap is true and s1 is deliberately unbound (D3D9
		// feedback guard, see the bind above). The old formula
		// `envBound = (!gRenderingSpheremap && reflectionTex != NULL)` was 0
		// there and the capture draws consumed the whole first-8 budget (the
		// 23:25:37.614 n=0..7 block), while the main-pass draws only logged
		// later via the frame-gap branch. Capture draws are now skipped here,
		// and envBound requires a sampleable raster so a NULL/detached raster
		// still reports 0. s1ok is the DEVICE stage-1 bind (what the shader
		// really samples), envMap/dims/fmt describe reflectionTex, pipe names
		// the configured vehicle pipe.
		// Time-keyed throttle (GetTickCount, wrap-safe): renderFrame advances
		// ~1800/s here (sub-passes), so the old 300-frame gap re-armed every
		// ~0.16 s. 5 s change-transition spacing now bounds it to <= ~1/5 s.
		if(!gRenderingSpheremap){
			static unsigned int s_reflN = 0;
			static DWORD s_reflLastMs = 0;
			if(vehDiagHot || s_reflN < 8u){
			static int s_reflLastIbl = -1;
			static int s_reflLastEnv = -1;
			static int s_reflLastS1 = -1;
			static int s_reflLastSpec = -1;
			static int s_reflLastGloss = -1;
			static int s_reflLastSkyR = -1, s_reflLastSkyG = -1, s_reflLastSkyB = -1;
			extern RwTexture *reflectionTex;
			extern IDirect3DTexture9 *g_iblTex;
			RwRaster *envRas = (reflectionTex && reflectionTex->raster) ? reflectionTex->raster : NULL;
			const int envOk = (envRas && envRas->width > 0 && envRas->height > 0) ? 1 : 0;
			const int iblBound = (dev && g_iblTex && !isIndoor) ? 1 : 0;
			const int envBound = (envOk && reflectionTex != NULL) ? 1 : 0;
			int s1ok = 0;
			if(dev){
				IDirect3DBaseTexture9 *s1tex = NULL;
				if(SUCCEEDED(dev->GetTexture(1, &s1tex))){
					s1ok = (s1tex != NULL) ? 1 : 0;
					if(s1tex) s1tex->Release();
				}
			}
			const int cubeBound = (envCube != NULL) ? 1 : 0;
			const int envQ = (int)(envEff * 100.0f + 0.5f);
			const int specQ = (int)(fxParams.shininess * 100.0f + 0.5f);
			const int glossQ = (int)(glossiness * 100.0f + 0.5f);
			const int skyRQ = (int)(skyPaint[0] * 255.0f + 0.5f);
			const int skyGQ = (int)(skyPaint[1] * 255.0f + 0.5f);
			const int skyBQ = (int)(skyPaint[2] * 255.0f + 0.5f);
			static int s_reflLastCube = -1;
			const bool changed = iblBound != s_reflLastIbl || envBound != s_reflLastEnv ||
				s1ok != s_reflLastS1 || cubeBound != s_reflLastCube ||
				specQ != s_reflLastSpec || glossQ != s_reflLastGloss ||
				skyRQ != s_reflLastSkyR || skyGQ != s_reflLastSkyG || skyBQ != s_reflLastSkyB;
			const unsigned int frameNow = (unsigned int)RWSRCGLOBAL(renderFrame);
			const DWORD nowMs = GetTickCount();
			const bool gap = (DWORD)(nowMs - s_reflLastMs) >= 5000u;
			if(s_reflN < 8u || (changed && gap)){
				extern int EnvCubeGetSize(void);
				dbglog("[VehRefl] frame=%u n=%u path=pbr envBound=%d ibl=%d s3=%p envMap=%p dims=%dx%d fmt=0x%X s1ok=%d envWeight=%.2f fresnel=%.2f spec=%.2f gloss=%.2f sky=(%.2f,%.2f,%.2f) shade=%d pipe=%d cube=%d cubeSize=%d vs=%p ps=%p",
				       frameNow, s_reflN, envBound, iblBound,
				       (void*)((iblBound && g_iblTex) ? g_iblTex : NULL),
				       (void*)reflectionTex,
				       envRas ? envRas->width : 0, envRas ? envRas->height : 0,
				       envRas ? (unsigned)envRas->cFormat : 0u,
				       s1ok,
				       envEff, refl.envFresnel, fxParams.shininess, glossiness,
				       skyPaint[0], skyPaint[1], skyPaint[2],
				       (flags & rpGEOMETRYLIGHT) ? 1 : 0,
				       config ? (int)config->vehiclePipe : -1,
				       cubeBound, EnvCubeGetSize(),
				       vehiclePBRVS, VehiclePBR_Modern);
				s_reflN++;
				s_reflLastMs = nowMs;
				s_reflLastIbl = iblBound;
				s_reflLastEnv = envBound;
				s_reflLastS1 = s1ok;
				s_reflLastCube = cubeBound;
				s_reflLastSpec = specQ;
				s_reflLastGloss = glossQ;
				s_reflLastSkyR = skyRQ;
				s_reflLastSkyG = skyGQ;
				s_reflLastSkyB = skyBQ;
			}
			}
		}

		// [CopTrim] bounded receipt (first 8 draws per process): names every
		// draw the unpainted-trim rule above caught, with the final env/IBL
		// config it executed with. Bounded statically, never floods.
		if(unpaintedBodyTrim)
			vehCopTrimReceipt(texName, nodeName, modelIndex, flags,
			                  material->color, matColRGBA, material->surfaceProps,
			                  origSurfType, surfType, bodyPaintMarker ? 1 : 0,
			                  hasEnv1 ? 1 : 0, hasEnv2 ? 1 : 0, hasSpec ? 1 : 0,
			                  rawShininess, envEff, fxParams.shininess,
			                  refl.iblAmbientWeight,
			                  (dev && g_iblTex && !isIndoor) ? 1 : 0,
			                  skyPaint, glossiness, specular,
			                  specularTintR * (1.0f - metallicness), metallicness);
		// [VehPaint] bounded receipt (see the helper in vehicle_state.cpp):
		// the helper's own budget is "first 8 per frame, every 2 s" — also
		// draw-rate keyed (424 [VehPaint] lines/run) — so the CALL now sits
		// behind vehReceiptGate: first 8 receipts, then a paint/bind change
		// after ~5 s, else a forced 60 s summary. The helper itself is out
		// of this file's write scope and stays untouched; the call reads only
		// values this mesh already uploaded.
		{
			static vehReceiptGate s_paintGate = { 0, 0 };
			static const char *s_paintTex = NULL;
			static int s_paintMask = -1, s_paintIbl = -1, s_paintMetal = -1;
			static unsigned int s_paintR = 0, s_paintG = 0, s_paintB = 0;
			if(vehDiagHot || s_paintGate.logged < (unsigned int)vehReceiptGate::FIRST){
				const int paintMask = (refl.envMask > 0.0f && CarPipe::reflectionMask) ? 1 : 0;
				const int paintIbl = (dev && g_iblTex && !isIndoor) ? 1 : 0;
				const int paintMetal = (int)(metallicness * 100.0f + 0.5f);
				const unsigned int paintR = (unsigned int)(matColRGBA.red * 255.0f + 0.5f);
				const unsigned int paintG = (unsigned int)(matColRGBA.green * 255.0f + 0.5f);
				const unsigned int paintB = (unsigned int)(matColRGBA.blue * 255.0f + 0.5f);
				const bool paintChanged = (texName != s_paintTex || paintMask != s_paintMask
					|| paintIbl != s_paintIbl || paintMetal != s_paintMetal
					|| paintR != s_paintR || paintG != s_paintG || paintB != s_paintB);
				if(s_paintGate.armed(paintChanged)){
					s_paintTex = texName;
					s_paintMask = paintMask;
					s_paintIbl = paintIbl;
					s_paintMetal = paintMetal;
					s_paintR = paintR;
					s_paintG = paintG;
					s_paintB = paintB;
					vehPaintReceipt(texName, matColRGBA, matColSrc, envEff, fxParams.shininess,
					                paintMask,
					                refl.iblAmbientWeight, paintIbl,
					                skyPaint, ambientPS, metallicness);
				}
			}
		}
		// [CopPaint] bounded receipt (see the helper): emergency-vehicle paint
		// only, first 8 cop draws of a frame, every 2 s. Reads only values
		// this mesh already uploaded.
		if(vehCopTexName(texName) || IsVehicleCopByID(modelIndex))
			vehCopPaintReceipt(texName, surfType, matColRGBA, matColSrc, paintType,
			                   paintRowSpec, paintRowGloss,
			                   paintRowTintR, paintRowTintG, paintRowTintB,
			                   paintRowNoise, paintRowEdge,
			                   envEff, fxParams.shininess,
			                   (refl.envMask > 0.0f && CarPipe::reflectionMask) ? 1 : 0,
			                   refl.iblAmbientWeight, (dev && g_iblTex && !isIndoor) ? 1 : 0,
			                   skyPaint,
			                   glossiness, specular, specularTintR * (1.0f - metallicness), metallicness,
			                   (int)renderingWheel, noiseScale, edgeBlend,
			                   flags, rawShininess, frameChrome ? 1 : 0,
			                   chromePromoted ? 1 : 0, refl.chromeThreshold);

		// ---- body alpha decision (vehicle parity delta #2) -----------------
		// Ref: vehiclePipe.cpp:3480-3627 (TAC + paint-marker alpha 16). The
		// paint marker (material alpha 16) means "this mesh uses the vehicle
		// paint colour" - it is NOT a translucency value. Feeding it into the
		// alpha decision blended body meshes against the texture alpha of
		// unused DXT3/DXT5 blocks (tex.a ~ 0) -> see-through roofs and
		// dissolving panels. Only a real material alpha may drive blending.
		const bool matPaintMarker = (material->color.alpha == 16);
		const bool matTranslucent = (material->color.alpha != 255 && !matPaintMarker);
		// Per-texture alpha class, classified LAZILY here: the opaque path is
		// the only consumer of the verdict (glass/light/rubber returned
		// above), and the scan locks the texture. First-sight cached; the
		// INI key texAlphaClassify gates it, 0 = legacy decision everywhere.
		const int texAlphaClass = (config && config->texAlphaClassify
			&& material->texture && material->texture->raster)
			? vehClassifyTextureAlpha(material->texture) : TAC_UNKNOWN;
		int blendOn;
		float shaderAlpha;	// c43.w: 1 = force PS output alpha 1, 0 = texture alpha
		const char *bodyAlphaClass = "unknown";
		const char *bodyAlphaVerdict = "unknown-opaque";
		switch(texAlphaClass){
		case TAC_OPAQUE:	// alpha channel unused -> force opaque output
			blendOn = 0; shaderAlpha = 1.0f;
			bodyAlphaClass = "opaque"; bodyAlphaVerdict = "tac-opaque";
			break;
		case TAC_CUTOUT:	// 0/255 mask -> alpha test, no blending
			blendOn = 0; shaderAlpha = 0.0f;
			bodyAlphaClass = "cutout"; bodyAlphaVerdict = "tac-cutout";
			break;
		case TAC_FADED:		// real intermediate alpha -> blend with texture alpha
			blendOn = 1; shaderAlpha = 0.0f;
			bodyAlphaClass = "faded"; bodyAlphaVerdict = "tac-faded-blend";
			break;
		case TAC_UNKNOWN:	// classifier off / unsupported format / lock failure
		default:
			// SAFE DEFAULT (vanilla probe): vanilla enables blending on
			// vertexAlpha || matA != 255 (CustomCarEnvMapPipeline.cpp:433 /
			// defaultFuncs.cpp:539), but the PBR PS does NOT consume vertex
			// alpha in its output alpha - main() returns lerp(diff.a, 1,
			// c43.w) (VehiclePBR_Modern.hlsl:848). Blending on vertex alpha
			// alone therefore only exposes raw texture alpha (unused DXT3
			// blocks ~0 -> an opaque body draws translucent). Blend only for
			// a real material alpha, and force output alpha 1 for the
			// alpha-16 paint marker so the unclassified fallback lands on
			// the same opaque result the classified path resolves it to.
			blendOn = matTranslucent ? 1 : 0;
			shaderAlpha = matPaintMarker ? 1.0f : 0.0f;
			bodyAlphaClass = matPaintMarker ? "marker" :
			                 (matTranslucent ? "translucent" : "unknown");
			bodyAlphaVerdict = matPaintMarker ? "marker-opaque" :
			                   (matTranslucent ? "mat-blend" : "unknown-opaque");
			break;
		}
		// A real material alpha always asks for blending (marker excluded).
		if(matTranslucent){
			blendOn = 1;
			shaderAlpha = 0.0f;
			bodyAlphaClass = "translucent";
			bodyAlphaVerdict = "mat-blend";
		}
		// ... but a CLASSIFIED texture owns the decision (m2293 reconcile in
		// the ref): an OPAQUE/CUTOUT texture must not blend just because the
		// material alpha is < 255, or its unused alpha channel blends it away.
		if(texAlphaClass == TAC_OPAQUE || texAlphaClass == TAC_CUTOUT){
			blendOn = 0;
			shaderAlpha = (texAlphaClass == TAC_OPAQUE) ? 1.0f : 0.0f;
			bodyAlphaClass = (texAlphaClass == TAC_OPAQUE) ? "opaque" : "cutout";
			bodyAlphaVerdict = (texAlphaClass == TAC_OPAQUE) ? "tac-opaque" : "tac-cutout";
		}
		// [VehGlass2] body-named glass demoted by the ghost guard: when the
		// TEXTURE really carries alpha (FADED/CUTOUT), that alpha is usable
		// translucency and the pane must keep blending. The OPAQUE/UNKNOWN
		// case is the ghost-car case (a paint panel with an unused alpha
		// channel) and keeps the forced-opaque decision above unchanged -
		// otherwise every DXT3/DXT5 panel with dead alpha dissolves again.
		if(glassDemoted && (texAlphaClass == TAC_FADED || texAlphaClass == TAC_CUTOUT)){
			blendOn = 1;
			shaderAlpha = 0.0f;
			bodyAlphaClass = "demoted";
			bodyAlphaVerdict = "demoted-blend";
		}
		// ---- cabin alpha policy (root-cause fix #2, docs/reports/vehicle-cabin-dark.md)
		// Cabin geometry is SOLID: its material alpha byte is an SA DFF
		// artifact (0/16/32/48), never translucency. Before this arm the
		// dash ran blend=1 with PS alpha = texture alpha (runtime
		// [VehGlass2] demoted-glass draw tex='vehicledash32' matA=0 TAC=FADED
		// blend=1 shaderAlpha=0.00) = a translucent cabin surface blended over
		// the dark interior, and cabin textures carrying A32/A48 went to the
		// window shader. Force the opaque output-alpha-1 contract (same as
		// TAC_OPAQUE) for every cabin mesh. The entry alpha TEST is left
		// untouched so a genuine cutout (instrument dial / spoke mask) keeps
		// its holes instead of turning into a solid quad.
		if(cabinMesh){
			blendOn = 0;
			shaderAlpha = 1.0f;
			bodyAlphaClass = "cabin";
			bodyAlphaVerdict = "cabin-solid";
		}
		// [VehInterior] receipt (throttled 2 s, first cabin draw of the window):
		// proves the cabin fix in one line - tintLifted=1 + matCol white for a
		// near-black cabin tint, blend=0 shaderAlpha=1.00 for a solid cabin.
		// Pre-fix the same draws logged [VehBlack] base=0.000/0.003 and
		// [VehGlass2] demoted-glass blend=1 shaderAlpha=0.00.
		if(cabinMesh && dbglog_throttle("VehInterior")){
			dbglog("[VehInterior] tex='%s' surf=%d matA=%d TAC=%s tintSrc=(%d,%d,%d) tintLifted=%d "
			       "matCol=(%.3f,%.3f,%.3f) blend=%d shaderAlpha=%.2f atest=entry",
			       texName ? texName : "", surfType, material->color.alpha,
			       vehAlphaClassName(texAlphaClass),
			       (int)matColSrc.red, (int)matColSrc.green, (int)matColSrc.blue,
			       cabinTintLifted ? 1 : 0,
			       matColRGBA.red, matColRGBA.green, matColRGBA.blue, blendOn, shaderAlpha);
		}
		// ---- alpha-test policy for the classified draw ---------------------
		// CUTOUT is a binary 0/255 mask: enable the test (GREATER at a mid
		// ref) so its holes are discarded instead of blended. OPAQUE has no
		// usable alpha: force ALWAYS for this draw (the reference's "alpha
		// 1" contract) so a leftover GREATER from another mesh cannot eat
		// it. FADED/UNKNOWN keep the entry test. Written through all three
		// layers and restored right after the draw (glass-path pattern).
		int savedAlphaFunc = 0, savedAlphaRef = 0;
		DWORD savedAlphaTestEnable = TRUE;
		bool alphaTestForced = false;
		if(texAlphaClass == TAC_CUTOUT || texAlphaClass == TAC_OPAQUE){
			RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &savedAlphaFunc);
			RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &savedAlphaRef);
			RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &savedAlphaTestEnable);
			alphaTestForced = true;
			if(texAlphaClass == TAC_CUTOUT){
				RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONGREATER);
				RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)0x60);
				RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
				RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_GREATER);
				RwD3D9SetRenderState(D3DRS_ALPHAREF, 0x60);
				if(d3d9device){
					d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
					d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
					d3d9device->SetRenderState(D3DRS_ALPHAREF, 0x60);
				}
			}else{
				RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
				RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_ALWAYS);
				if(d3d9device)
					d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
			}
		}
		// [VehBodyAlpha] bounded receipt (first 16 body draws of the run):
		// names the class, the inputs and the exact state the draw below
		// executes with. Read AFTER the alpha-test force block above so
		// atest/af/aref are the post-decision values.
		vehBodyAlphaReceipt(bodyAlphaClass, material->color.alpha,
		                    hasAlpha ? 1 : 0, texAlphaClass, blendOn ? 1 : 0,
		                    texName, bodyAlphaVerdict);
		{
			// Resolver block (VehiclePBR_Modern.hlsl c43): x = chromeTextureDetail
			// (metal albedo detail 0..1), y = metal class flag (1 = SURFACE_CAR_CHROME),
			// z = rimGain, w = shaderAlpha (unchanged). Paint/wheels carry x/y with
			// the metal flag 0 -> the shader's metal terms are multiplied by 0, so
			// every non-chrome draw is bit-identical to the pre-resolver output.
			float alphaP[4] = {
				vp.chromeTexDetail,
				(surfType == SURFACE_CAR_CHROME) ? 1.0f : 0.0f,
				vp.rimGain,
				shaderAlpha
			};
			RwD3D9SetPixelShaderConstant(43, alphaP, 1);
		}
		// [VehGlass2] what the demoted-glass draw actually got: the final
		// blend/alpha decision this mesh applied (same variables the state
		// writes below use). TAC=OPAQUE + blend=0 is the opaque-black-window
		// proof for an X8/DXT texture with no usable alpha; TAC=FADED/CUTOUT
		// with blend=1 means the pane is translucent and any black left is
		// the shader's colour, not this path. vehReceiptGate (first 8, then
		// a tex/alpha-contract change after >=5 s, else a 60 s summary)
		// replaces the wall-time-only 2 s dbglog_throttle.
		if(glassDemoted){
			static vehReceiptGate s_g2oGate = { 0, 0 };
			static const char *s_g2oTex = NULL;
			static int s_g2oMatA = -1, s_g2oHasA = -1, s_g2oTac = -1, s_g2oBlend = -1;
			static unsigned int s_g2oSha = 0;
			const unsigned int g2oSha = (unsigned int)(shaderAlpha * 100.0f + 0.5f);
			const bool g2oChanged = (texName != s_g2oTex
				|| (int)material->color.alpha != s_g2oMatA
				|| (hasAlpha ? 1 : 0) != s_g2oHasA
				|| (int)texAlphaClass != s_g2oTac
				|| (blendOn ? 1 : 0) != s_g2oBlend || g2oSha != s_g2oSha);
			if(s_g2oGate.armed(g2oChanged)){
				s_g2oTex = texName;
				s_g2oMatA = (int)material->color.alpha;
				s_g2oHasA = hasAlpha ? 1 : 0;
				s_g2oTac = (int)texAlphaClass;
				s_g2oBlend = blendOn ? 1 : 0;
				s_g2oSha = g2oSha;
				dbglog("[VehGlass2] demoted-glass draw tex='%s' matA=%d hasA=%d TAC=%s blend=%d shaderAlpha=%.2f atest=%s",
				       texName ? texName : "", material->color.alpha, hasAlpha ? 1 : 0,
				       vehAlphaClassName(texAlphaClass), blendOn ? 1 : 0, shaderAlpha,
				       texAlphaClass == TAC_CUTOUT ? "GREATER/0x60"
				       : (texAlphaClass == TAC_OPAQUE ? "ALWAYS" : "entry"));
			}
		}
		// Mirror the per-mesh blend decision through all three layers
		// (rw cache -> RW driver cache -> raw device), same reason as :2425.
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(blendOn ? TRUE : FALSE));
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, blendOn ? TRUE : FALSE);
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, blendOn ? TRUE : FALSE);

		bool pbrVsOk = vehDedupeVS(&vehDedupe, vehiclePBRVS, "vehpbr_vs");
		void *pbrPs = vehDedupePS(&vehDedupe, VehiclePBR_Modern, "vehpbr_ps");

		// [VehiclePBR] MESH@frame receipt — its own vehReceiptGate: first 8
		// mesh receipts, then on a texture/flags/shader change after ~5 s,
		// else a forced 60 s summary. It used to inherit vehLogThisFrame
		// (armed once per 3600 cb invocations) and then printed for EVERY
		// mesh of that atomic — 9 lines x mesh count per trigger, i.e. the
		// bulk of the 21,338 [VehiclePBR] lines/run. Field names unchanged.
		static vehReceiptGate s_meshGate = { 0, 0 };
		static RwTexture *s_meshTex = NULL;
		static RwUInt32 s_meshFlags = 0;
		static void *s_meshVS = NULL;
		static void *s_meshPS = NULL;
		if(vehDiagHot || s_meshGate.logged < (unsigned int)vehReceiptGate::FIRST){
			const bool meshChanged = (material->texture != s_meshTex || flags != s_meshFlags
				|| vehiclePBRVS != s_meshVS || VehiclePBR_Modern != s_meshPS);
			if(s_meshGate.armed(meshChanged)){
				s_meshTex = material->texture;
				s_meshFlags = flags;
				s_meshVS = vehiclePBRVS;
				s_meshPS = VehiclePBR_Modern;
				RwUInt32 frame = RWSRCGLOBAL(renderFrame);
				dbglog("[VehiclePBR] MESH@frame=%u: glossiness=%.2f specular=%.2f specTintR=%.2f carcolsShine=%.2f", frame, glossiness, specular, specularTintR, fxParams.shininess);
				dbglog("[VehiclePBR] MESH@frame=%u: envIntensity slider=%.3f eff=%.3f (reflection profile)", frame, refl.envIntensityRaw, refl.EnvIntensity());
				dbglog("[VehiclePBR] MESH@frame=%u: ambientPS=(%.2f,%.2f,%.2f,%.2f) iblTex=%p", frame, ambientPS[0], ambientPS[1], ambientPS[2], ambientPS[3], g_iblTex);
				dbglog("[VehiclePBR] MESH@frame=%u: tex=%p matCol=(%.2f,%.2f,%.2f,%.2f) flags=0x%X", frame, material->texture, matColRGBA.red, matColRGBA.green, matColRGBA.blue, matColRGBA.alpha, flags);
				dbglog("[VehiclePBR] MESH@frame=%u: surfProps amb=%.2f diff=%.2f spec=%.2f", frame, surfProps.ambient, surfProps.diffuse, surfProps.specular);
				extern IDirect3DTexture9 *g_normalBufferTex;
				dbglog("[VehiclePBR] MESH@frame=%u: normalBuf=%p dualPass=%d", frame, g_normalBufferTex, config->dualPassVehicle);
				// Paint bisect diagnostics: which VS color terms are active
				dbglog("[VehiclePBR] MESH@frame=%u: bits PRELIT=%d LIGHT=%d MODULATE=%d", frame,
					!!(flags & rpGEOMETRYPRELIT), !!(flags & rpGEOMETRYLIGHT), !!(flags & rpGEOMETRYMODULATEMATERIALCOLOR));
				{
					RwRGBAReal tcDbg = GetTimecycleAmbientPBR();
					extern RpLight *&pDirect;
					RwRGBAReal sunDbg; sunDbg.red = 0; sunDbg.green = 0; sunDbg.blue = 0; sunDbg.alpha = 0;
					if(pDirect) sunDbg = pDirect->color;
					dbglog("[VehiclePBR] MESH@frame=%u: tcAmb=(%.2f,%.2f,%.2f) sunCol=(%.2f,%.2f,%.2f) nExtra=%d",
						frame, tcDbg.red, tcDbg.green, tcDbg.blue, sunDbg.red, sunDbg.green, sunDbg.blue, NumExtraDirLightsInWorld);
				}
			}
		}

		// [WheelSpec] receipt for the wheel-atomic rim/hub draws (see helper).
		// Runs after the per-mesh alpha decision above, so the logged device
		// blend/test is exactly what the draw below executes with.
		if(renderingWheel){
			float wheelC22[4] = { glossiness, specular, specularTintR * (1.0f - metallicness), metallicness };
			float wheelC23[3] = { (float)renderingWheel, noiseScale, edgeBlend };
			vehWheelSpecReceipt("opaque", material->texture, matColRGBA, matColSrc,
			                    wheelC22, wheelC23,
			                    gRenderingSpheremap ? NULL : (const void*)reflectionTex,
			                    (dev && g_iblTex && !isIndoor) ? (const void*)g_iblTex : NULL,
			                    isIndoor ? 1 : 0, VehiclePBR_Modern, vehiclePBRVS,
			                    hasAlpha ? 1 : 0, renderingWheel);
		}

		// Quarter-res depth prepass batched per-atomic before the main mesh
		// loop (plan #2): one Begin/End bracket per atomic, not per mesh.

		D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);

		// Hand the alpha-test bundle back (only forced for OPAQUE/CUTOUT
		// above) before the PipeChain classify draw, which owns its states.
		if(alphaTestForced){
			RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)savedAlphaFunc);
			RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)savedAlphaRef);
			RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)savedAlphaFunc));
			RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)savedAlphaRef);
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, savedAlphaTestEnable);
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)savedAlphaFunc));
				d3d9device->SetRenderState(D3DRS_ALPHAREF, savedAlphaRef);
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, savedAlphaTestEnable);
			}
		}

		// PipeChain classify pack (see buildingPipe): R=class, G=gloss,
		// B=spec(F0), A=metallicness — the same final values the pipe just
		// fed into pipeUploadPBR (post surface-type/chrome promotion).
		{
			extern bool PipeChain_ConsumerReady(void);
			extern bool PipeChain_ClassifyBegin(float, float, float, float);
			extern void PipeChain_ClassifyEnd(void);
			if(PipeChain_ConsumerReady()
			   && PipeChain_ClassifyBegin((float)surfType, glossiness, specular, metallicness)){
				D3D9Render(resEntryHeader, instancedData);
				PipeChain_ClassifyEnd();
				vehDedupeForcePS(&vehDedupe, VehiclePBR_Modern); // Begin forced PipeChainShader
			}
		}
		continue;
	}
	vehDedupeLog(&vehDedupe, "EnvPBR");
	// Exit hygiene — route through the SHARED vehiclePipe_cleanup() instead of
	// the hand-rolled copy this cb used to run. The Env cb was the only vehicle
	// callback that never called it, so its exit unbound the textures but left
	// the s3/s4/s5 SAMPLER states behind (s3 = g_iblTex CLAMP/LINEAR, s4 =
	// normal buffer CLAMP/LINEAR, s5 = Forward+ tile POINT/CLAMP) — those stick
	// on every later FFP/HUD/particle draw that reuses those stages, while the
	// building side resets them at buildingPipe.cpp:1222. cleanup() covers
	// VS/PS NULL + s1/s2/s3/s4/s5 unbind + stage1 ops + the sampler resets.
	vehiclePipe_cleanup();
	// Parts cleanup() does not cover: this cb is the only vehicle path that
	// can leave stage2/stage3 colour ops enabled.
	RwD3D9SetTextureStageState(3, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(3, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	// s3/s4/s5 are bound RAW in this cb (dev->SetTexture — g_iblTex, the normal
	// buffer, the Forward+ tile), so RW's per-stage texture cache for them can
	// read NULL while the DEVICE still holds the texture: the
	// RwD3D9SetTexture(NULL, n) calls inside vehiclePipe_cleanup() then no-op
	// (cache already NULL) and the handoff leaves those textures bound on
	// stages the next pass may rebind as render targets (feedback lock / black
	// read). cleanup() did the rw-set; this raw pass guarantees layer (3) —
	// same two-step as buildingPipe's PBR exit.
	if(d3d9device){
		d3d9device->SetTexture(3, NULL);
		d3d9device->SetTexture(4, NULL);
		d3d9device->SetTexture(5, NULL);
	}
	// Hand back the stage-1 (env) / stage-2 (mask) / stage-3 (IBL) sampler
	// tuples snapshotted at entry (pair of the vehForceEnvSampler forces at the
	// binds). cleanup() above normalized stage 3 to WRAP/LINEAR for the shared
	// stages; this restores exactly what this cb received, including a POINT
	// entry that the [IblSamp] receipt reports.
	if(d3d9device){
		vehSamplerSet(3, &iblS3Entry);
		vehSamplerSet(2, &maskS2Entry);
		vehSamplerSet(1, &envS1Entry);
	}
	// Restore render state saved at entry.
	//
	// The rw-only sets alone are layer (1): the per-mesh paths above force
	// states on L2/L3 as well and not all of them restore (opaque path:
	// ALPHABLENDENABLE = blendOn with no restore at all; glass/light path:
	// BLENDOP = ADD with no restore; VERTEXALPHA is left at the last mesh's
	// value). The stored-shadow decals (CShadows::RenderStoredShadows) run
	// right after the car draw and read exactly these states, so every state
	// this cb can have moved is handed back through pipeDeviceStateSet
	// (L1+L2+L3 chokepoint).
	RwRenderStateSet(rwRENDERSTATEFOGCOLOR, (void*)fog);
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, alphablendenable);
	pipeDeviceStateSet(D3DRS_SRCBLEND, vehiclePipe_blendToD3D(src, D3DBLEND_SRCALPHA));
	pipeDeviceStateSet(D3DRS_DESTBLEND, vehiclePipe_blendToD3D(dst, D3DBLEND_INVSRCALPHA));
	pipeDeviceStateSet(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)alphafunc));
	pipeDeviceStateSet(D3DRS_ALPHAREF, (RwUInt32)alphatestref);
	pipeDeviceStateSet(D3DRS_ALPHATESTENABLE, alphatestenable);
	pipeDeviceStateSet(D3DRS_BLENDOP, blendop);
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, zwrite ? TRUE : FALSE);
	vehiclePipe_logExitState("VehExitPBR");
}

void
CCustomCarEnvMapPipeline__CustomPipeRenderCB_Env(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	if(!repEntry || !object || !config) return;
	if(!envCarVS || !envCarPS){
		if(dbglog_throttle("EnvCarShaderMissing"))
			dbglog("[VEH] envCar shaders missing VS=%p PS=%p", envCarVS, envCarPS);
		return;
	}
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpAtomic *atomic;
	RwInt32	numMeshes;
	RwBool noFx;
	CustomEnvMapPipeMaterialData *envData;
	CustomSpecMapPipeMaterialData *specData;
	RpMaterial *material;
	RwUInt32 materialFlags;
	RwBool hasEnv1, hasEnv2, hasSpec, hasAlpha;
	struct {
		float fresnel;
		float power;
		float lightmult;
		float shininess;
	} fxParams;
	struct {
		float ambient;
		float diffuse;
		float specular;
		float prelight;
	} surfProps;
	RwV3d eye;
	RwMatrix lightmat;
	float transform[16];

	atomic = (RpAtomic*)object;

	_rwD3D9EnableClippingIfNeeded(object, type);

	pipeGetComposedTransformMatrix(atomic, transform);
	vehSanitizeMatrix16(transform);
	RwD3D9SetVertexShaderConstant(0, transform, 4);
	pipeGetWorldMatrix(transform);
	vehSanitizeMatrix16(transform);
	RwD3D9SetVertexShaderConstant(30, transform, 4);
	{
		RwCamera *curCam = (RwCamera*)RWSRCGLOBAL(curCamera);
		RwFrame *camFrame = curCam ? RwCameraGetFrame(curCam) : NULL;
		RwMatrix *camLTM = camFrame ? RwFrameGetLTM(camFrame) : NULL;
		if(camLTM) eye = camLTM->pos;
		else { eye.x = 0.0f; eye.y = 0.0f; eye.z = 0.0f; }
	}
	eye.x = vehFiniteOr0(eye.x);
	eye.y = vehFiniteOr0(eye.y);
	eye.z = vehFiniteOr0(eye.z);
	RwD3D9SetVertexShaderConstant(34, &eye, 1);
	RwD3D9SetPixelShaderConstant(2, &eye, 1);
	// Null-frame guard (mirror of the _EnvPBR sibling at :1842) — LTM invert
	// below dereferences the frame.
	RwFrame *atomicFrame = RpAtomicGetFrame(atomic);
	if(!atomicFrame){
		static int logOnce = 0;
		if(!logOnce){ dbglog("ENV_CB: NULL frame for atomic %p, skipping", atomic); logOnce++; }
		return;
	}
	RwMatrix *envLTM = RwFrameGetLTM(atomicFrame);
	if(!envLTM || RwMatrixInvert(&lightmat, envLTM) == NULL){
		RwMatrixSetIdentity(&lightmat);
		if(dbglog_throttle("inv_lightmat_envcb"))
			dbglog("[VEHICLE] ENV_CB: %s -> identity light matrix",
				envLTM ? "singular atomic LTM" : "atomic LTM NULL");
	}
	if(flags & rpGEOMETRYLIGHT)
		uploadLights(&lightmat);
	else
		uploadNoLights();

	//CVector *sunPos = (CVector*)(*(DWORD*)0xB79FD0 * 12 + 0xB7CA50);
	//RwD3D9SetPixelShaderConstant(3, &sunPos, 1);

	resEntryHeader = (RxD3D9ResEntryHeader *)(repEntry + 1);
	instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);
	if(resEntryHeader->indexBuffer != NULL)
		RwD3D9SetIndices(resEntryHeader->indexBuffer);
	_rwD3D9SetStreams(resEntryHeader->vertexStream,resEntryHeader->useOffsets);
	RwD3D9SetVertexDeclaration(resEntryHeader->vertexDeclaration);
	numMeshes = resEntryHeader->numMeshes;

	int alphafunc;
	int alpharef;
	int src, dst;
	int fog;
	// VERTEXALPHA is rewritten per mesh below (hasAlpha) -> snapshot the entry
	// value or the last mesh's alpha gate leaks to every later draw.
	RwUInt32 vertexalpha;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphafunc);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alpharef);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &src);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &dst);
	RwRenderStateGet(rwRENDERSTATEFOGCOLOR, &fog);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &vertexalpha);

	noFx = CVisibilityPlugins__GetAtomicId(atomic) & 0x6000 || !(flags & rpGEOMETRYLIGHT);
	// Same once-per-draw reflection profile as the _EnvPBR sibling.
	const ReflectionProfile refl = ResolveReflectionProfile();
	fxParams.fresnel = refl.envFresnel;
	fxParams.power = vehFiniteOr0(refl.envPower);
	fxParams.lightmult = CCustomCarEnvMapPipeline__m_EnvMapLightingMult;

	surfProps.prelight = flags & rpGEOMETRYPRELIT ? 1.0f : 0.0f;

	// Env (s1) / mask (s2) sampler guard: this legacy cb binds s1/s2 without
	// forcing sampler state, so a stale POINT (min/mag/mip) or WRAP left by an
	// earlier pass makes the env reflection blocky (POINT mip on a small
	// mipmapped source) or fold at the edges. Snapshot the entry tuples (before
	// any sampler write) so the exit can hand them back exactly, force
	// LINEAR/LINEAR/LINEAR + CLAMP/CLAMP, and print ONE throttled [EnvSamp]
	// receipt only when something actually changed. Gated on entry.valid so a
	// failed Get can never force without a matching restore.
	VehSamplerState envS1Entry, maskS2Entry;
	vehSamplerGet(1, &envS1Entry);
	vehSamplerGet(2, &maskS2Entry);
	{
		VehSamplerState want;
		want.min = want.mag = want.mip = D3DTEXF_LINEAR;
		want.addrU = want.addrV = D3DTADDRESS_CLAMP;
		want.valid = true;
		const bool s1Changed = envS1Entry.valid &&
			(envS1Entry.min != want.min || envS1Entry.mag != want.mag ||
			 envS1Entry.mip != want.mip || envS1Entry.addrU != want.addrU ||
			 envS1Entry.addrV != want.addrV);
		const bool s2Changed = maskS2Entry.valid &&
			(maskS2Entry.min != want.min || maskS2Entry.mag != want.mag ||
			 maskS2Entry.mip != want.mip || maskS2Entry.addrU != want.addrU ||
			 maskS2Entry.addrV != want.addrV);
		if(s1Changed) vehSamplerSet(1, &want);
		if(s2Changed) vehSamplerSet(2, &want);
		if((s1Changed || s2Changed) && dbglog_throttle("EnvSamp"))
			dbglog("[EnvSamp] force LINEAR/CLAMP s1=%d s2=%d | "
			       "s1 was min=%lu mag=%lu mip=%lu addr=%lu/%lu | "
			       "s2 was min=%lu mag=%lu mip=%lu addr=%lu/%lu",
			       s1Changed, s2Changed,
			       (unsigned long)envS1Entry.min, (unsigned long)envS1Entry.mag,
			       (unsigned long)envS1Entry.mip, (unsigned long)envS1Entry.addrU,
			       (unsigned long)envS1Entry.addrV,
			       (unsigned long)maskS2Entry.min, (unsigned long)maskS2Entry.mag,
			       (unsigned long)maskS2Entry.mip, (unsigned long)maskS2Entry.addrU,
			       (unsigned long)maskS2Entry.addrV);
	}
	pipeSetTexture(reflectionTex, 1);
	pipeSetTexture(CarPipe::reflectionMask, 2);

	// Per pixel lights. ForcePS variants (as in the _EnvPBR sibling at :2617):
	// the plain variants zero c5/c12 when the sun lacks rpLIGHTLIGHTATOMICS ->
	// missing sun spec / wrong L vector.
	// legacyFaithful (V2): respect rpLIGHTLIGHTATOMICS via the gated PS upload.
	if(vehLegacyFaithful())
		pipeUploadLightColorPS(pDirect, REG_directCol);
	else
		pipeUploadLightColorForcePS(pDirect, REG_directCol);
	pipeUploadLightDirectionForcePS(pDirect, REG_directDir);
	for(int i = 0; i < 6; i++){
		// Array entries can be NULL (same guard as neo_render.cpp:170);
		// RpLightGetType dereferences the light.
		RpLight *extra = pExtraDirectionals ? pExtraDirectionals[i] : NULL;
		if(i < NumExtraDirLightsInWorld && extra && RpLightGetType(extra) == rpLIGHTDIRECTIONAL){
			pipeUploadLightColorPS(extra, REG_directCol+i+1);
			pipeUploadLightDirectionPS(extra, REG_directDir+i+1);
		}else{
			pipeUploadZeroPS(REG_directCol+i+1);
			pipeUploadZeroPS(REG_directDir+i+1);
		}
	}


	// PERF2: same per-callback dedupe as the EnvPBR sibling (see VehBindDedupe).
	VehBindDedupe envDedupe;
	vehDedupeInit(&envDedupe);

	for(; numMeshes--; instancedData++){
		material = instancedData->material;
		if(!material)
			continue;

		if(instancedData->material->color.alpha == 0)
			continue;

		vehDedupeTexture(&envDedupe, vehMaterialTexture(material), 0);

		hasAlpha = instancedData->vertexAlpha != 0 || instancedData->material->color.alpha != 255;
		// Mirror the per-mesh blend decision through all three layers
		// (rw cache -> RW driver cache -> raw device), same reason as :3636:
		// RwRenderStateSet no-ops when the cache already holds the value and
		// a foreign raw write left the lower layers disagreeing.
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)hasAlpha);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, hasAlpha ? TRUE : FALSE);
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, hasAlpha ? TRUE : FALSE);

		// Plugin-slot guard: non-positive offset points outside the material.
		envData = (CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0)
			? *GETENVMAP(material) : NULL;
		specData = (CCustomCarEnvMapPipeline__ms_specularMapPluginOffset > 0)
			? *GETSPECMAP(material) : NULL;

		fxParams.shininess = 0.0f;
		surfProps.specular = 0.0f;
		if(!noFx){
			materialFlags = *(RwUInt32*)&material->surfaceProps.specular;
			hasEnv1 = !!(materialFlags & 1);
			hasEnv2 = !!(materialFlags & 2);
			hasSpec = !!(materialFlags & 4) && !renderingWheel;
			if(RpMatFXMaterialGetEffects(material) != rpMATFXEFFECTENVMAP){
				hasEnv1 = false;
				hasEnv2 = false;
				hasSpec = false;
			}
			// Plugin data can be NULL even when the flag bit is set.
			if(!envData){
				hasEnv1 = false;
				hasEnv2 = false;
			}
			if(!specData)
				hasSpec = false;

			if(hasEnv1 || hasEnv2){
				fxParams.shininess = vehFiniteOr0(envData->GetShininess());
				// Don't let this get too high because strong reflections make the vehicle darker
//				float l = min(CCustomCarEnvMapPipeline__m_EnvMapLightingMult, 0.5f);
//				fxParams.shininess *= 15.0f * l * config->envShininessMult;
				fxParams.shininess *= 8.0f * refl.envShininessMult;
				// vehEnvIntensity master: Env's shininess is the env blend
				// factor, so intensity is a straight scale (exactly 1.0 at
				// shipped defaults -> unchanged).
				fxParams.shininess = vehScaleIfNot1(fxParams.shininess, refl.EnvIntensity());
			}
			fxParams.shininess = vehFiniteOr0(fxParams.shininess);
			fxParams.fresnel = vehFiniteOr0(fxParams.fresnel);
			fxParams.power = vehFiniteOr0(fxParams.power);

			if(hasSpec){
				surfProps.specular = vehFiniteOr0(specData->specularity);
				surfProps.specular *= 3.0f * refl.envSpecularityMult;
			}
		}

		vehUploadMatCol(flags, material, REG_matCol);
		surfProps.ambient = vehFiniteOr0(material->surfaceProps.ambient);
		surfProps.diffuse = vehFiniteOr0(material->surfaceProps.diffuse);
		surfProps.specular = vehFiniteOr0(surfProps.specular);
		if(surfProps.ambient > 0.1f && surfProps.ambient < 0.8f)
			surfProps.ambient = max(surfProps.ambient, 0.8f);
		RwD3D9SetVertexShaderConstant(REG_surfProps, &surfProps, 1);
		RwD3D9SetVertexShaderConstant(21, &fxParams, 1);
		RwD3D9SetPixelShaderConstant(0, &surfProps, 1);
		RwD3D9SetPixelShaderConstant(1, &fxParams, 1);

		bool envVsOk = vehDedupeVS(&envDedupe, envCarVS, "envcar_vs");
		vehDedupePS(&envDedupe, envCarPS, "envcar_ps");

		if(envVsOk)
			D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);
	}
	vehDedupeLog(&envDedupe, "Env");
	// Exit hygiene via the SHARED cleanup (same as the _EnvPBR sibling), then
	// restore the states saved at entry. The hand-rolled unbind this replaces
	// left the saved alpha/blend/fog states un-restored.
	vehiclePipe_cleanup();
	// Hand back the s1/s2 sampler tuples snapshotted at the bind above (after
	// cleanup(), which normalizes the shared stage samplers). Restores a POINT/
	// WRAP entry exactly; vehSamplerSet no-ops on an invalid tuple.
	vehSamplerSet(2, &maskS2Entry);
	vehSamplerSet(1, &envS1Entry);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)alphafunc);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)alpharef);
	// fxAdditiveBlend wrote ONE/ONE through L1+L2+L3 for every env/spec mesh
	// (vehiclePipe_fxAdditiveBlend :1567-1584); a cache-only restore here left
	// the RW driver cache and the raw device on the additive pair, and the
	// stored-shadow decal (CShadows::RenderStoredShadows) inherits the blend
	// pair - it drew additive instead of alpha-blended. Hand both factors back
	// through the chokepoint, same as the EnvPBR exit (:4706-4713).
	pipeDeviceStateSet(D3DRS_SRCBLEND, vehiclePipe_blendToD3D(src, D3DBLEND_SRCALPHA));
	pipeDeviceStateSet(D3DRS_DESTBLEND, vehiclePipe_blendToD3D(dst, D3DBLEND_INVSRCALPHA));
	RwRenderStateSet(rwRENDERSTATEFOGCOLOR, (void*)fog);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)vertexalpha);
	// Alpha bundle on all three layers: the rw sets above no-op when the cache
	// already holds the entry value, so a foreign raw write to the driver
	// cache / device would survive a cache-only restore.
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, vertexalpha ? TRUE : FALSE);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)alphafunc));
	RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)alpharef);
	if(d3d9device){
		d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, vertexalpha ? TRUE : FALSE);
		d3d9device->SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)alphafunc));
		d3d9device->SetRenderState(D3DRS_ALPHAREF, (RwUInt32)alpharef);
	}
	vehiclePipe_logExitState("VehExitEnv");
}

// One pipe callback per vehicle pipeline style. Extracted from the Switch
// shield so the shield can fence the dispatch with SEH: a fault inside any
// callback (per-mesh draw, legacy pipe) then still runs the __finally
// hand-back instead of leaking the forced depth state. POD-only (C2712).
static void
vehiclePipe_switchDispatch(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	// legacyFaithful (V6-V12, V14 master gate): every vehicle draw runs the
	// game's own PC callback 0x5D9900 (CAR_PC branch = EAXJMP, the only
	// byte-faithful path today). Skips IV/Modern-PBR/custom Env/Neo/Xbox/
	// Leeds-VCS/Mobile/PS2 paths and the lens path. Default unchanged.
	if(vehLegacyFaithful()){
		CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe(repEntry, object, type, flags);
		return;
	}
	switch(config->vehiclePipe){
	case CAR_PS2:
		CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2(repEntry, object, type, flags);
		break;
	case CAR_PC:
		CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe(repEntry, object, type, flags);
		break;
	case CAR_XBOX:
		CCustomCarEnvMapPipeline__CustomPipeRenderCB_Xbox(repEntry, object, type, flags);
		break;
	case CAR_SPEC:
		CCustomCarEnvMapPipeline__CustomPipeRenderCB_Specular(repEntry, object, type, flags);
		break;
	case CAR_NEO:
		if(iCanHasNeoCar && !UG_mod)
			CarPipe::RenderCallback(repEntry, object, type, flags);
		else if(!UG_mod){
			// Restore the pre-24d911a graceful path: CarPipe has no shaders
			// (RenderCallback early-outs), so a missing neo car used to leave
			// a hole in the world. The PS2 cb needs no neo assets.
			if(dbglog_throttle("VehicleSkipped:NEO"))
				dbglog("[VEHICLE] CAR_NEO: neoCar=%d unavailable -> PS2 fallback",
					iCanHasNeoCar);
			CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2(repEntry, object, type, flags);
		}else if(dbglog_throttle("VehicleSkipped:NEO"))
			dbglog("[VEHICLE] CAR_NEO skipped: neoCar=%d UG_mod=%p (PS2 fallback disabled under UG)",
				iCanHasNeoCar, (void*)UG_mod);
		break;
	case CAR_LCS:
	case CAR_VCS:
		CCustomCarEnvMapPipeline__CustomPipeRenderCB_leeds(repEntry, object, type, flags);
		break;
	case CAR_MOBILE:
		if(iCanHasbuildingPipe)
			CCustomCarEnvMapPipeline__CustomPipeRenderCB_mobile(repEntry, object, type, flags);
		else if(!UG_mod){
			// Mirror the NEO/MODERN graceful path: the mobile cb needs the
			// building shaders, the PS2 cb needs none, so a missing building
			// pipe used to leave a hole in the world.
			if(dbglog_throttle("VehicleSkipped:MOBILE"))
				dbglog("[VEHICLE] CAR_MOBILE: buildingPipe=%d unavailable -> PS2 fallback",
					iCanHasbuildingPipe);
			CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2(repEntry, object, type, flags);
		}else if(dbglog_throttle("VehicleSkipped:MOBILE"))
			dbglog("[VEHICLE] CAR_MOBILE skipped: buildingPipe=%d UG_mod=%p (PS2 fallback disabled under UG)",
				iCanHasbuildingPipe, (void*)UG_mod);
		break;
	case CAR_ENV:
		if(iCanHasbuildingPipe && iCanHasNeoCar)
			CCustomCarEnvMapPipeline__CustomPipeRenderCB_Env(repEntry, object, type, flags);
		else if(dbglog_throttle("VehicleSkipped:ENV"))
			dbglog("[VEHICLE] CAR_ENV skipped: buildingPipe=%d neoCar=%d", iCanHasbuildingPipe, iCanHasNeoCar);
		break;
	case CAR_MODERN:
		if(iCanHasNeoCar)
			CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR(repEntry, object, type, flags);
		else if(!UG_mod){
			if(dbglog_throttle("VehicleSkipped:MODERN"))
				dbglog("[VEHICLE] CAR_MODERN: neoCar=%d unavailable -> PS2 fallback",
				       iCanHasNeoCar);
			CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2(repEntry, object, type, flags);
		}else if(dbglog_throttle("VehicleSkipped:MODERN"))
			dbglog("[VEHICLE] CAR_MODERN skipped: neoCar=%d UG_mod=%p (PS2 fallback disabled under UG)",
			       iCanHasNeoCar, (void*)UG_mod);
		break;
	case CAR_GTAIV:
		// User request (@4485): IV preset vehicles must use MODERN PBR renderer
		// (VehiclePBR_Modern main + vehiclePBRVS, full env/IBL/spec/glass), not
		// the frozen gtaivVehiclePS diffuse-only path. Route to EnvPBR like
		// CAR_MODERN; buildingPipe/colorFilter/ivGrade stay on IV preset values.
		if(iCanHasNeoCar)
			CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR(repEntry, object, type, flags);
		else if(!UG_mod){
			if(dbglog_throttle("VehicleSkipped:GTAIV"))
				dbglog("[VEHICLE] CAR_GTAIV: neoCar=%d unavailable -> PS2 fallback",
				       iCanHasNeoCar);
			CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2(repEntry, object, type, flags);
		}else if(dbglog_throttle("VehicleSkipped:GTAIV"))
			dbglog("[VEHICLE] CAR_GTAIV skipped: neoCar=%d UG_mod=%p (PS2 fallback disabled under UG)",
			       iCanHasNeoCar, (void*)UG_mod);
		break;
	}
}

void
CCustomCarEnvMapPipeline__CustomPipeRenderCB_Switch(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	if(!repEntry || !object || !config){
		dbglog("SWITCH_CB: bail repEntry=%p object=%p config=%p", repEntry, object, config);
		return;
	}
	// legacyFaithful (V6-V12, V14 master gate, defense): bypass the Switch
	// state shield and dispatch entirely; the vanilla PC callback runs. The
	// hook install is skipped under legacyFaithful too (hookVehiclePipe).
	if(vehLegacyFaithful()){
		CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe(repEntry, object, type, flags);
		return;
	}
	// Exit-crash guard install (no-op once installed): the RpMaterial plugin
	// registry exists by the first vehicle draw, so this is the reliable
	// trigger even if the pipeline-creation order ever changes.
	InstallCustomEnvMatDtorGuard();
	// State shield for EVERY pipe (restores b7396c4 behaviour). postfx hands
	// over raw D3D9 state that can disagree with the rw cache (see postfx
	// Save/RestoreRawGeomStates), and the legacy callbacks (PS2/Xbox/GTAIV/
	// Env/Mobile/NEO/leeds) do not repair that themselves. 24d911a gated this
	// block to CAR_MODERN only, which brought back the ghost-shell /
	// translucent-vehicle artefacts on the legacy pipes.
	bool stateShield = true;
	RwUInt32 savedCull = 0;
	PipeAlphaState savedAlpha;
	RwBool savedZWriteRw = TRUE;
	RwUInt32 savedZWriteCache = TRUE;
	DWORD savedZWriteDev = TRUE;
	DWORD savedTextureFactor = 0;
	if(stateShield){
		savedCull = pipeEnterCullMode();
		savedAlpha = pipeEnterAlphaMode();
		RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &savedZWriteRw);
		RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &savedZWriteCache);
		// d3d9device is a live game global pointer; every other device read in
		// this file is NULL-guarded, keep the same parity here.
		if(d3d9device){
			d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &savedZWriteDev);
			// TEXTUREFACTOR has no rw render state; several legacy cbs write it
			// raw (Xbox env branches), so shield the device value here too.
			d3d9device->GetRenderState(D3DRS_TEXTUREFACTOR, &savedTextureFactor);
		}
		if(!savedZWriteRw || !savedZWriteCache || !savedZWriteDev){
			if(dbglog_throttle("VehicleZWrite"))
				dbglog("[VEHICLE] ZWRITE off/desynced on entry (rw=%d cache=%u dev=%d) - forcing TRUE for cb",
					(int)savedZWriteRw, savedZWriteCache, (int)savedZWriteDev);
		}
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		ZState_ForceZWrite(TRUE, "VehSwitch");
		pipeForceAlphaBlock();
	}
	// Fenced dispatch: the shield hand-back below runs on the normal return
	// AND on a fault inside any pipe callback (the exception keeps unwinding
	// afterwards), so the forced depth state is never left behind.
	__try {
		vehiclePipe_switchDispatch(repEntry, object, type, flags);
	} __finally {
		if(stateShield){
			pipeExitAlphaMode(savedAlpha);
			// ZWRITE hand-back: the rw cache value is the authority and it is
			// pushed to L1 + the device (zstate.h owns L3). The old literal
			// restore wrote the raw DEVICE snapshot back after the cb had been
			// repaired: a device that merely lagged one draw behind (rw=1
			// cache=1 dev=0 at entry) was re-committed while pending==applied,
			// so the applied[]-gated flush could never repair it and the
			// "desync" became permanent (same fix as the building Switch).
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)savedZWriteRw);
			ZState_ForceZWrite((BOOL)savedZWriteRw, "VehSwitch_exit");
			if(d3d9device)
				d3d9device->SetRenderState(D3DRS_TEXTUREFACTOR, savedTextureFactor);
			pipeExitCullMode(savedCull);
			// True handoff to the next pass. The per-callback receipts
			// (VehExitPBR/VehExitEnv) run BEFORE this restore, so they report the
			// cb-internal state, not what CShadows::RenderStoredShadows actually
			// inherits (the stored decal runs after the vehicle Switch). This line
			// is the post-restore truth: rw/drv/dev should agree here, and stage0
			// is the FFP state the decal pass never authors itself.
			vehiclePipe_logExitState("VehExitSwitch");
		}
	}
	fixSAMP();
}

void
setVehiclePipeCB(RxPipelineNode *node, RxD3D9AllInOneRenderCallBack callback)
{
	CCustomCarEnvMapPipeline__Init();
	// legacyFaithful (V6-V12, V14 master gate): install the game's own PC
	// callback (0x5D9900) instead of the Switch.
	RxD3D9AllInOneSetRenderCallBack(node, vehLegacyFaithful()
		? CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe
		: CCustomCarEnvMapPipeline__CustomPipeRenderCB_Switch);
}

RpAtomic*
CVisibilityPlugins__RenderWheelAtomicCB(RpAtomic *atomic)
{
	if(!atomic) return atomic;
	// renderingWheel suppresses the spec path on every vehicle mesh; a fault
	// inside the atomic draw must not latch it at 1 for the rest of the
	// process (the __finally also restores a nested caller's value instead of
	// clearing it). Same fenced-dispatch pattern as the vehicle Switch.
	const int prevRenderingWheel = renderingWheel;
	renderingWheel = 1;
	__try {
		AtomicDefaultRenderCallBack(atomic);
	} __finally {
		renderingWheel = prevRenderingWheel;
	}
	return atomic;
}

int CCarFXRenderer__IsCCPCPipelineAttached(RpAtomic *atomic)
{
	// CLASS 6: Simplified — always returns false (car pipe disabled via hook at 0x5D5B80)
	(void)atomic;
	return false;
}

#include "debugmenu_public.h"
RwTexture *RwTextureRead_HACK(const RwChar * name, const RwChar * maskName)
{
	if(strcmp(name, "xvehicleenv128") == 0)
		return RwTextureRead("vehicleenvmap128", maskName);
	return RwTextureRead(name, maskName);
}

void
hookVehiclePipe(void)
{
	// legacyFaithful (V6-V12, V14 master gate, stronger option per plan
	// §2.5): do not intercept the render-callback setter at 0x5D9FE9, so the
	// game's own CreatePipe keeps its vanilla callback 0x5D9900 directly.
	if(vehLegacyFaithful()){
		if(dbglog_first("LegacyFaithfulVeh"))
			dbglog("[LegacyFaithful] vehicle gates active (V1-V15; vehiclePipe -> 0x5D9900, hook 0x5D9FE9 skipped)");
	}else{
		InjectHook(0x5D9FE9, setVehiclePipeCB);
	}
	InterceptCall(&CCustomCarEnvMapPipeline__PreRenderUpdate_orig, CCustomCarEnvMapPipeline__PreRenderUpdate, 0x5D5B10);
	InjectHook(0x7323C0, CVisibilityPlugins__RenderWheelAtomicCB, PATCH_JUMP);

	// TEMP - disable car pipe
#if 0
	InjectHook(0x5D5B80, CCarFXRenderer__IsCCPCPipelineAttached, PATCH_JUMP);
	Nop(0x4C8907, 5);	// don't auto-assign on vehicles
	*(float*)0x8A7780 = 1.0f;	// hardcoded coefficient
//	Nop(0x4C8899, 5);	// don't set coefficient
	Nop(0x4C982F, 5);	// don't update coefficient for lighting
#endif
	// temp hack RwTextureRead to read other env map
	if(betaEnvmaptest){
		InjectHook(0x80483C, RwTextureRead_HACK);
		if(DebugMenuLoad()){
			DebugMenuAddVarBool32("SkyGFX", "Beta Env map test", &betaEnvmaptest, nil);
			DebugMenuAddVar("SkyGFX", "envmap tweak 1", &envmap1tweak, nil, 0.1f, 0.0f, 10.0f);
			DebugMenuAddVar("SkyGFX", "envmap tweak 2", &envmap2tweak, nil, 0.1f, 0.0f, 10.0f);
		}
	}

}
