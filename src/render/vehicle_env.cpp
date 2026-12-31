// vehicle_env.cpp - env-map transforms, reflection profile and IBL
// terms. Split from vehiclePipe.cpp (pure move); role contract in
// vehicle_env.h.
#include "vehicle_env.h"
#include "vehicle_glass.h"
#include "diagnostics.h"
#include "neo.h"

// Finite-value filters (same idiom as buildingPipe.cpp / pipeline_lights.cpp):
// NaN fails the self-compare, +/-Inf fails the FLT_MAX bound. Valid finite
// values pass through bit-identical.
static inline bool
vehEnvFinite(float v)
{
	return v == v && v <= 3.402823466e+38f && v >= -3.402823466e+38f;
}
static inline float
vehEnvFiniteOr0(float v)
{
	return vehEnvFinite(v) ? v : 0.0f;
}
static bool
vehEnvMatrixFinite(const RwMatrix *m)
{
	const float *f = (const float*)m;
	for(int i = 0; i < 12; i++)
		if(!vehEnvFinite(f[i]))
			return false;
	return true;
}
static void
vehEnvMatrixIdentity(RwMatrix *m)
{
	memset(m, 0, sizeof(RwMatrix));
	m->right.x = m->up.y = m->at.z = 1.0f;
	m->flags = rwMATRIXTYPEORTHONORMAL;
}
// ---- moved body (verbatim from vehiclePipe.cpp) ----
VehReflLegacyScalars vehResolveLegacyReflScalars(void);
float vehScaleIfNot1(float v, float scale)
{
	if(scale == 1.0f)
		return v;
	// Non-finite scale/value would poison the shader constant (NaN -> black
	// in SM3.0); valid finite inputs still produce the exact old product.
	if(!vehEnvFinite(v) || !vehEnvFinite(scale))
		return 0.0f;
	return v * scale;
}

float black4f[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
// (white4f removed: zero references anywhere in the tree.)

int betaEnvmaptest = 0;
float envmap1tweak = 1.0f;
float envmap2tweak = 1.0f;

CPool<CustomEnvMapPipeAtomicData> *&gEnvMapPipeAtmDataPool = *(CPool<CustomEnvMapPipeAtomicData>**)0xC02D2C;

void*
CustomEnvMapPipeAtomicData::operator new(size_t size)
{
	(void)size;
	// Pool global is NULL before pool creation / after CGame shutdown; callers
	// already treat a NULL return as "pool full" and skip, never deref.
	if(!gEnvMapPipeAtmDataPool)
		return NULL;
	return gEnvMapPipeAtmDataPool->New();
}

// ---------------------------------------------------------------------------
// Exit-crash guard: CustomEnvMapPipeMatData dtor vs. already-destroyed pool.
//
// skygfx_crash_2026-12-20_235053.dmp: EIP 0x5D95CE (`sub eax,[ecx]`),
// ecx = [0xC02D28] = NULL -> read of 0x0. 0xC02D28 is the game's
// CustomEnvMapPipeMatDataPool (string tag at 0x86BEE8).
//
// Ordering proven from gta_sa.exe:
//   CGame shutdown 0x53CA61 / 0x53CA75 -> 0x5D5AD0 -> 0x5DA130 destroys the
//   three custom-pipe pools and NULLs 0xC02D28/0xC02D2C/0xC02D30;
//   later RwEngineTerminate -> 0x7F2E20 -> material destroy -> RpMaterialDestroy
//   0x74DA20 -> registry dtor 0x5D95B0, which does `mov ecx,[0xC02D28]`
//   unconditionally and indexes the dead pool.
// The registered dtor is swapped for a guard that clears the material slot
// once the pool is gone (the original's own tail action: slot = NULL) and
// calls through while the pool is alive. RpMaterial plugin list layout
// verified in the exe: registry 0x8D62A4, list at [registry+0x14], dtor
// [entry+0x24], next [entry+0x34] (0x8084A0 registration / 0x808740 dispatch).
// ---------------------------------------------------------------------------
typedef void (__cdecl *CustomEnvMatDtor_t)(void *object, int offset, int size);
static CustomEnvMatDtor_t s_envMatDtor_orig = NULL;
static int s_envMatDtorState = 0;	// 0 = not installed, 1 = installed
static bool s_envMatDtorLogged = false;
static CustomEnvMatDtor_t s_carEnvMatSetupDtor_orig = NULL;
static int s_carEnvMatSetupDtorState = 0;
static bool s_carEnvMatSetupDtorLogged = false;

static void __cdecl
CustomEnvMatDtorGuard(void *material, int offset, int size)
{
	if(*(void**)0xC02D28 == NULL){
		__try {
			if(!material)
				return;
			void **slot = (void**)((char*)material + offset);
			void *v = *slot;
			if(v && v != (void*)0xC02D18)
				*slot = NULL;
			if(!s_envMatDtorLogged){
				s_envMatDtorLogged = true;
				const char *texname = "?";
				__try {
					RwTexture *tex = *(RwTexture**)material;
					if(tex) texname = tex->name;
				} __except(EXCEPTION_EXECUTE_HANDLER) { texname = "?"; }
				dbglog("[EXITGUARD] CustomEnvMapPipeMatData dtor after pool destroy: material=%p offset=%d data=%p tex='%s' - slot cleared (0x5D95CE avoided)",
					material, offset, v, texname);
			}
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			// Shutdown teardown: never let a bad slot pointer escalate.
		}
		return;
	}
	s_envMatDtor_orig(material, offset, size);
}

static void __cdecl
CustomCarEnvMatSetupDtorGuard(void *object, int offset, int size)
{
	// 0x810C60 (CCustomCarEnvMapPipeline material-setup dtor, registry 0x8D62A4)
	// indexes C9AB74 by arg1 and passes the slot to 0x810CA0, which dereferences
	// it (crash eip=0x810CB2 read [slot+0x14], fault=0x2095F478, stale slot).
	// This fires during RwEngineTerminate material destruction after env-map pools
	// are already destroyed (C02D28==NULL). Skip cleanup/free entirely: no slot
	// write because 0x810C60 uses arg1 as a raw offset into C9AB74.
	if(*(void**)0xC02D28 == NULL){
		if(!s_carEnvMatSetupDtorLogged){
			s_carEnvMatSetupDtorLogged = true;
			dbglog("[EXITGUARD] CustomCarEnvMapPipeSetup dtor after pool destroy: obj=%p off=%d size=%d - skipped (0x810CB2 avoided)",
				object, offset, size);
		}
		return;
	}
	s_carEnvMatSetupDtor_orig(object, offset, size);
}

void
InstallCustomEnvMatDtorGuard(void)
{
	if(s_envMatDtorState == 1 && s_carEnvMatSetupDtorState == 1)
		return;
	__try {
		unsigned char *registry = (unsigned char*)0x8D62A4;
		unsigned char *entry = *(unsigned char**)(registry + 0x14);
		for(int i = 0; entry && i < 64; i++){
			void **dtor = (void**)(entry + 0x24);
			if(s_envMatDtorState != 1 && *dtor == (void*)0x5D95B0){
				s_envMatDtor_orig = (CustomEnvMatDtor_t)*dtor;
				*dtor = (void*)CustomEnvMatDtorGuard;
				s_envMatDtorState = 1;
				dbglog("[EXITGUARD] env-map material dtor guarded (registry entry %p)", entry);
			}else if(s_carEnvMatSetupDtorState != 1 && *dtor == (void*)0x810C60){
				s_carEnvMatSetupDtor_orig = (CustomEnvMatDtor_t)*dtor;
				*dtor = (void*)CustomCarEnvMatSetupDtorGuard;
				s_carEnvMatSetupDtorState = 1;
				dbglog("[EXITGUARD] car-env material setup dtor guarded (registry entry %p)", entry);
			}
			if(s_envMatDtorState == 1 && s_carEnvMatSetupDtorState == 1)
				return;
			entry = *(unsigned char**)(entry + 0x34);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		dbglog("[EXITGUARD] registry walk faulted; guard not installed");
	}
}

RwMatrix carfx_view, carfx_env1Inv, carfx_env2Inv;
static RwV3d carfx_lightdir;	// view space
RwFrame *carfx_env1Frame, *carfx_env2Frame;

// File-level cache state (promoted from function-static so it can be nulled on
// device reset). One POD struct per xform variant so the shared core below can
// operate on either; types match the original per-field statics exactly.
struct VehEnv2Cache {
	void *lastobject;
	CustomEnvMapPipeMaterialData *lastenvdata;
	RwUInt16 lastrenderframe;
	float lastTransX, lastTransY;
	float lastx, lasty;
};
static VehEnv2Cache s_env2xformCache;
static VehEnv2Cache s_env2xformPcCache;

static void
vehEnv2CacheReset(VehEnv2Cache &c)
{
	c.lastobject = NULL;
	c.lastenvdata = NULL;
	c.lastrenderframe = 0;
	c.lastTransX = 0.0f;
	c.lastTransY = 0.0f;
	c.lastx = 0.0f;
	c.lasty = 0.0f;
}

static RwMatrix s_setupEnv_lastmat;
static void *s_setupEnv_lastobject = NULL;
static RwFrame *s_setupEnv_lastfrm = NULL;
static RwUInt16 s_setupEnv_lastrenderframe = 0;

// Leeds reflections
D3DMATRIX envtexmat;

CustomEnvMapPipeAtomicData*
CCustomCarEnvMapPipeline__AllocEnvMapPipeAtomicData(RpAtomic *atomic)
{
	InstallCustomEnvMatDtorGuard();
	if(!atomic)
		return NULL;
	// Plugin-slot guard: a non-positive offset would read outside the atomic
	// (same check the PS2 callback runs before GETENVMAP).
	if(CCustomCarEnvMapPipeline__ms_envMapAtmPluginOffset <= 0)
		return NULL;
	CustomEnvMapPipeAtomicData *atmEnvData = *GETENVMAPATM(atomic);
	if(atmEnvData == NULL){
		atmEnvData = new CustomEnvMapPipeAtomicData;
		// Pool exhaustion returns NULL from operator new; callers check for
		// NULL ("pool full"), so never touch the slot before that check.
		if(atmEnvData){
			// POD struct: new leaves fields uninitialized, so zero the used fields explicitly.
			atmEnvData->trans = 0;
			atmEnvData->posx = 0;
			atmEnvData->posy = 0;
			*GETENVMAPATM(atomic) = atmEnvData;
		}
	}
	return atmEnvData;
}
static bool s_vehiclePipeInitialized = false;

// Env-map orientation frames. Engine-side RwFrame objects (not
// D3DPOOL_DEFAULT resources) holding the fixed env1 rotation / env2 identity
// that the inverse matrices in PreRenderUpdate are derived from. Created once
// and re-ensured per frame so a missing frame can never leave the inverses
// stale (see ReleaseVehiclePipeCaches / PreRenderUpdate).
static void
EnsureEnvFrames(void)
{
	static RwV3d axis_X = { 1.0, 0.0, 0.0 };
	static RwV3d axis_Y = { 0.0, 1.0, 0.0 };
	static RwV3d axis_Z = { 0.0, 0.0, 1.0 };

	if(carfx_env1Frame == NULL){
		carfx_env1Frame = RwFrameCreate();
		if(carfx_env1Frame){
			if(betaEnvmaptest)
				RwMatrixRotate(RwFrameGetMatrix(carfx_env1Frame), &axis_X, 60.0f, rwCOMBINEREPLACE);
			else{
				RwMatrixRotate(RwFrameGetMatrix(carfx_env1Frame), &axis_X, 33.0, rwCOMBINEREPLACE);
				RwMatrixRotate(RwFrameGetMatrix(carfx_env1Frame), &axis_Y, -33.0, rwCOMBINEPOSTCONCAT);
				RwMatrixRotate(RwFrameGetMatrix(carfx_env1Frame), &axis_Z, 50.0, rwCOMBINEPOSTCONCAT);
			}
			RwFrameUpdateObjects(carfx_env1Frame);
			RwFrameGetLTM(carfx_env1Frame);
		}
	}
	if(carfx_env2Frame == NULL){
		carfx_env2Frame = RwFrameCreate();
		if(carfx_env2Frame){
			RwFrameSetIdentity(carfx_env2Frame);
			RwFrameUpdateObjects(carfx_env2Frame);
		}
	}
}

void
CCustomCarEnvMapPipeline__Init(void)
{
	if(s_vehiclePipeInitialized){
		return;
	}
	s_vehiclePipeInitialized = true;
	dbglog("CCustomCarEnvMapPipeline__Init: first-time init");

	// Log the active pipe mapping for debugging
	static const char* pipeNames[] = {"PS2", "PC", "Xbox", "Specular", "Mobile", "Neo", "Leeds", "VCS", "Env", "GTAIV", "Modern"};
	int pipeIdx = config->vehiclePipe;
	if(pipeIdx >= 0 && pipeIdx < 11)
		dbglog("[PIPE] vehiclePipe=%d (%s) → CCustomCarEnvMapPipeline__CustomPipeRenderCB_%s",
			pipeIdx, pipeNames[pipeIdx],
			pipeIdx == CAR_MODERN ? "Env (PBR)" :
			pipeIdx == CAR_ENV ? "Env" :
			pipeIdx == CAR_NEO ? "NeoCallback" :
			pipeIdx == CAR_GTAIV ? "GTAIV" : "Switch");
	static const char* buildPipeNames[] = {"PS2", "Xbox", "GTAIV", "PBR"};
	if(config->buildingPipe >= 0 && config->buildingPipe < 4)
		dbglog("[PIPE] buildingPipe=%d (%s) → shader=%s",
			config->buildingPipe, buildPipeNames[config->buildingPipe],
			config->buildingPipe == BUILDING_PBR ? "buildingPBRPS" : "legacy");

	// Null-guard: ensure D3D device is available before any D3D calls
	if(!d3d9device){
		dbglog("CCustomCarEnvMapPipeline__Init: d3d9device is NULL, aborting");
		s_vehiclePipeInitialized = false;
		return;
	}

	// Exit-crash guard: swap the env-map material-data plugin dtor for a
	// pool-NULL-safe one (see CustomEnvMatDtorGuard above). Retried from
	// AllocEnvMapPipeAtomicData until the registry entry exists.
	InstallCustomEnvMatDtorGuard();

	// Initialize vehicle classification from game data files
	extern void VehShaders_Init(const char *gameDir);
	char gameDir[MAX_PATH];
	DWORD gameDirLen = GetModuleFileNameA(NULL, gameDir, MAX_PATH);
	if(gameDirLen == 0 || gameDirLen >= MAX_PATH)
		gameDir[0] = 0;	// no valid exe path: never scan uninitialised stack
	char *lastSlash = strrchr(gameDir, '\\');
	if(lastSlash) *lastSlash = '\0';
	VehShaders_Init(gameDir);

	// Initialize weather system (multi-timecyc)
	extern void Weather_Init(const char *gameDir);
	Weather_Init(gameDir);

	// Initialize wheel system (shared wheel DFFs)
	extern void Wheels_Init(const char *gameDir);
	Wheels_Init(gameDir);

	reflectionTex = reflectionTex ? reflectionTex : RwTextureCreate(nil);
	if(reflectionTex)
		RwTextureSetFilterMode(reflectionTex, rwFILTERLINEAR);

	MakeEnvmapCam();
	MakeEnvmapRasters();

	CreateShaders();

	// PBR pipeline does not depend on Neo car tweaking table data.
	// Ensure the Neo flag is set so CAR_MODERN/CAR_ENV render paths
	// fire even when neo\carTweakingTable.dat is absent.
	iCanHasNeoCar = 1;

	EnsureEnvFrames();

	envtexmat.m[0][0] = 0.5f;
	envtexmat.m[0][1] = 0.0f;
	envtexmat.m[0][2] = 0.0f;
	envtexmat.m[0][3] = 0.0f;

	envtexmat.m[1][0] = 0.0f;
	envtexmat.m[1][1] = -0.5f;
	envtexmat.m[1][2] = 0.0f;
	envtexmat.m[1][3] = 0.0f;

	envtexmat.m[2][0] = 0.0f;
	envtexmat.m[2][1] = 0.0f;
	envtexmat.m[2][2] = 0.0f;
	envtexmat.m[2][3] = 0.0f;

	envtexmat.m[3][0] = 0.5f;
	envtexmat.m[3][1] = 0.5f;
	envtexmat.m[3][2] = 0.0f;
	envtexmat.m[3][3] = 1.0f;

	// [VehEnv] init receipt (bounded: one per successful Init): the s1 env
	// source pointer/raster format plus the envtexmat constants. A NULL
	// raster here means the env map is not sampleable (unbound env on the
	// PBR/Env/mobile s1 consumers) until MakeEnvmapRasters attaches one.
	RwRaster *envRas = reflectionTex ? reflectionTex->raster : NULL;
	dbglog("[VehEnv] init tex=%p raster=%p fmt=0x%x %dx%d mat=%.2f/%.2f/%.2f/%.2f env1=%p env2=%p",
		(void*)reflectionTex, (void*)envRas,
		envRas ? (unsigned)envRas->cFormat : 0u,
		envRas ? envRas->width : 0, envRas ? envRas->height : 0,
		envtexmat.m[0][0], envtexmat.m[1][1], envtexmat.m[3][0], envtexmat.m[3][1],
		(void*)carfx_env1Frame, (void*)carfx_env2Frame);
}

void (*CCustomCarEnvMapPipeline__PreRenderUpdate_orig)(void);
void
CCustomCarEnvMapPipeline__PreRenderUpdate(void)
{
	RwV3d l;

	RwCamera *curCam = (RwCamera*)RWSRCGLOBAL(curCamera);
	if(!curCam) return;
	RwFrame *camFrame = RwCameraGetFrame(curCam);
	if(!camFrame) return;
	RwMatrix *camLTM = RwFrameGetLTM(camFrame);
	if(!camLTM) return;
	if(RwMatrixInvert(&carfx_view, camLTM) == NULL || !vehEnvMatrixFinite(&carfx_view)){
		vehEnvMatrixIdentity(&carfx_view);
		if(dbglog_throttle("inv_carfx_view"))
			dbglog("[VEHICLE] PreRenderUpdate: singular/non-finite camera LTM -> identity view matrix");
	}
	// Re-ensure the env orientation frames (no-op while they exist): a
	// missing frame would skip the inverse refresh below and leave the env
	// texture matrix stale (setupEnv uses carfx_env1Inv/env2Inv).
	EnsureEnvFrames();

	if(pDirect){
		RwFrame *lightFrame = RpLightGetFrame(pDirect);
		if(lightFrame){
			RwMatrix *lightMat = RwFrameGetMatrix(lightFrame);
			if(lightMat){
				l = lightMat->at;
				RwV3dTransformVector(&carfx_lightdir, &l, &carfx_view);
				float len = RwV3dNormalize(&carfx_lightdir, &carfx_lightdir);
				// Non-finite game matrix normalises to NaN: fall back to up.
				if(len == 0.0f || !vehEnvFinite(len) ||
				   !vehEnvFinite(carfx_lightdir.x) ||
				   !vehEnvFinite(carfx_lightdir.y) ||
				   !vehEnvFinite(carfx_lightdir.z))
					carfx_lightdir = {0.0f, 1.0f, 0.0f};
			}
		}
	}

	if(carfx_env1Frame){
		RwMatrix *env1LTM = RwFrameGetLTM(carfx_env1Frame);
		if(!env1LTM || RwMatrixInvert(&carfx_env1Inv, env1LTM) == NULL ||
		   !vehEnvMatrixFinite(&carfx_env1Inv)){
			vehEnvMatrixIdentity(&carfx_env1Inv);
			if(dbglog_throttle("inv_carfx_env1"))
				dbglog("[VEHICLE] PreRenderUpdate: env1 %s -> identity",
					env1LTM ? "singular/non-finite LTM" : "LTM NULL");
		}
	}
	if(carfx_env2Frame){
		RwMatrix *env2LTM = RwFrameGetLTM(carfx_env2Frame);
		if(!env2LTM || RwMatrixInvert(&carfx_env2Inv, env2LTM) == NULL ||
		   !vehEnvMatrixFinite(&carfx_env2Inv)){
			vehEnvMatrixIdentity(&carfx_env2Inv);
			if(dbglog_throttle("inv_carfx_env2"))
				dbglog("[VEHICLE] PreRenderUpdate: env2 %s -> identity",
					env2LTM ? "singular/non-finite LTM" : "LTM NULL");
		}
	}

	CCustomCarEnvMapPipeline__PreRenderUpdate_orig();
}

// [VehEnv] transform/bind receipt (bounded: one attempt per frame + the 2 s
// "VehEnv" throttle). envData->texture is the exact texture the caller binds
// to s1 for this env pass; NULL texture / NULL raster is the unbound-env
// case. mat is the env matrix handed to the VS plus the derived xform pair.
static void
vehEnvLogXform(const char *which, const CustomEnvMapPipeMaterialData *envData,
	const RwMatrix *envmat, const float *envXform)
{
	static unsigned int s_lastFrame = 0xFFFFFFFFu;
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame == s_lastFrame)
		return;
	s_lastFrame = frame;
	if(!dbglog_throttle("VehEnv"))
		return;
	RwTexture *tex = envData ? envData->texture : NULL;
	RwRaster *ras = tex ? tex->raster : NULL;
	dbglog("[VehEnv] %s tex=%p raster=%p mat pos=%.2f,%.2f up=%.2f,%.2f,%.2f at=%.2f,%.2f,%.2f xf=%.3f,%.3f",
		which, (void*)tex, (void*)ras,
		envmat ? envmat->pos.x : 0.0f, envmat ? envmat->pos.y : 0.0f,
		envmat ? envmat->up.x : 0.0f, envmat ? envmat->up.y : 0.0f, envmat ? envmat->up.z : 0.0f,
		envmat ? envmat->at.x : 0.0f, envmat ? envmat->at.y : 0.0f, envmat ? envmat->at.z : 0.0f,
		envXform ? envXform[0] : 0.0f, envXform ? envXform[1] : 0.0f);
}

// Shared Env1 xform core (Env1Xform and Env1Xform_PC were duplicate copies of
// the same math; they differ only in envmat source, the tweak and the sign).
static void
vehEnv1XformCore(const RwMatrix *envmat, CustomEnvMapPipeMaterialData *envData,
	float *envXform, bool tweak, bool negateX, const char *which)
{
	float sclx = envData->GetTransScaleX()*50.0f;
	float scly = envData->GetTransScaleY()*50.0f;
	if(tweak && betaEnvmaptest){
		sclx *= envmap1tweak;
		scly *= envmap1tweak;
	}
	// zero trans-scale (or tweak) is legal -> guard the divisions below
	if(!(fabsf(sclx) > 1e-4f)) sclx = 1.0f;
	if(!(fabsf(scly) > 1e-4f)) scly = 1.0f;
	if(!vehEnvFinite(sclx)) sclx = 1.0f;
	if(!vehEnvFinite(scly)) scly = 1.0f;
	float px = vehEnvFiniteOr0(envmat->pos.x);
	float py = vehEnvFiniteOr0(envmat->pos.y);
	// fractional parts of pos/scl
	float tx = vehEnvFiniteOr0((px - ((float)(int)(px/sclx))*sclx)/sclx);
	float ty = vehEnvFiniteOr0((py - ((float)(int)(py/scly))*scly)/scly);
	envXform[0] = negateX ? -tx : tx;
	envXform[1] = ty;
	vehEnvLogXform(which, envData, envmat, envXform);
}

void
CCustomCarEnvMapPipeline__Env1Xform(RwMatrix *envmat,
	CustomEnvMapPipeMaterialData *envData, float *envXform)
{
	if(!envXform)
		return;
	if(!envData || !envmat){
		envXform[0] = envXform[1] = 0.0f;
		return;
	}
	vehEnv1XformCore(envmat, envData, envXform, true, false, "env1");
}

// get absolute fractional part of pos/scl, or 1 - fractional part
inline float scaledfract(float pos, float scl){
	int i;
	float f;
	if(!(fabsf(scl) > 1e-4f) || !vehEnvFinite(scl)) scl = 1.0f;
	if(!vehEnvFinite(pos)) pos = 0.0f;
	i = (int)(pos/scl);
	f = fabs((i*scl - pos)/scl);
	if(!vehEnvFinite(f)) f = 0.0f;
	return i & 1 ? f : 1.0 - f;
}

// Shared Env2 xform core: Env2Xform and Env2Xform_PC were byte-for-byte the
// same computation over separated cache statics; they differ only in cache
// instance, the x sign and the log tag. `cacheKey` reproduces the original
// per-variant object identity key (atomic).
static void
vehEnv2XformCore(RwMatrix *envmat, CustomEnvMapPipeMaterialData *envData,
	CustomEnvMapPipeAtomicData *atmEnvData, void *cacheKey,
	VehEnv2Cache &cache, float *envXform, bool negateX, const char *which)
{
	RwV3d diff, upnorm;
	float trans;
	float sclx = envData->GetTransScaleX()*50.0f;
	float scly = envData->GetTransScaleY()*50.0f;
	// zero trans-scale is legal -> scaledfract() divides by scl
	if(!(fabsf(sclx) > 1e-4f)) sclx = 1.0f;
	if(!(fabsf(scly) > 1e-4f)) scly = 1.0f;

	if(cache.lastrenderframe != RWSRCGLOBAL(renderFrame) ||
	   cache.lastobject != cacheKey ||
	   cache.lastenvdata != envData){
		envData->renderFrameCounter = RWSRCGLOBAL(renderFrame);
		cache.lastrenderframe = RWSRCGLOBAL(renderFrame);
		cache.lastobject = cacheKey;
		cache.lastenvdata = envData;

		float px = vehEnvFiniteOr0(envmat->pos.x);
		float py = vehEnvFiniteOr0(envmat->pos.y);
		float ax = vehEnvFiniteOr0(atmEnvData->posx);
		float ay = vehEnvFiniteOr0(atmEnvData->posy);
		float val1 = scaledfract(px, sclx) + scaledfract(py, scly);
		float val2 = scaledfract(ax, sclx) + scaledfract(ay, scly);

		diff = { px - ax, py - ay, 0.0 };

		if(RwV3dNormalize(&diff, &diff) == 0.0f ||
		   !vehEnvFinite(diff.x) || !vehEnvFinite(diff.y) || !vehEnvFinite(diff.z))
			diff = {0.0f, 1.0f, 0.0f};
		if(RwV3dNormalize(&upnorm, &envmat->up) == 0.0f ||
		   !vehEnvFinite(upnorm.x) || !vehEnvFinite(upnorm.y) || !vehEnvFinite(upnorm.z))
			upnorm = {0.0f, 1.0f, 0.0f};
		trans = vehEnvFiniteOr0(atmEnvData->trans);
		if(RwV3dDotProduct(&diff, &upnorm) < 0.0f){
			trans = trans - fabs(val2-val1);
			if(trans < 0.0f)
				trans += 1.0f;
		}else{
			trans = trans + fabs(val2-val1);
			if(trans >= 1.0f)
				trans -= 1.0f;
		}
		if(!vehEnvFinite(trans)) trans = 0.0f;

		cache.lastTransX = atmEnvData->trans = trans;
		cache.lastTransY = vehEnvFiniteOr0(envmat->at.x + envmat->at.y);
		if(cache.lastTransY > 0.1) cache.lastTransY = 0.1f;
		if(cache.lastTransY < 0.0) cache.lastTransY = 0.0f;
		if(envmat->at.z < 0.0f)
			cache.lastTransY = 1.0 - cache.lastTransY;
		cache.lastx = atmEnvData->posx = px;
		cache.lasty = atmEnvData->posy = py;
	}else{
		atmEnvData->trans = cache.lastTransX;
		atmEnvData->posx = cache.lastx;
		atmEnvData->posy = cache.lasty;
	}
	envXform[0] = negateX ? -cache.lastTransX : cache.lastTransX;
	envXform[1] = cache.lastTransY;
	vehEnvLogXform(which, envData, envmat, envXform);
}

void
CCustomCarEnvMapPipeline__Env2Xform(RpAtomic *atomic, RwMatrix *envmat,
	CustomEnvMapPipeMaterialData *envData, CustomEnvMapPipeAtomicData *atmEnvData, float *envXform)
{
	if(!envXform)
		return;
	if(!envData || !envmat || !atmEnvData){
		envXform[0] = envXform[1] = 0.0f;
		return;
	}
	vehEnv2XformCore(envmat, envData, atmEnvData, atomic, s_env2xformCache,
		envXform, false, "env2");
}

void
CCustomCarEnvMapPipeline__Env1Xform_PC(RpAtomic *atomic,
	CustomEnvMapPipeMaterialData *envData, float *envXform)
{
	static RwMatrix ident = { {1,0,0}, 0, {0,1,0}, 0, {0,0,1}, 0, {0,0,0}, 0 };
	if(!envXform)
		return;
	if(!envData){
		envXform[0] = envXform[1] = 0.0f;
		return;
	}
	RwFrame *envFrame = atomic
		? (RpAtomicGetClump(atomic) ? RpClumpGetFrame(RpAtomicGetClump(atomic)) : RpAtomicGetFrame(atomic))
		: NULL;
	RwMatrix *envmat = envFrame ? RwFrameGetLTM(envFrame) : NULL;
	if(!envmat || !vehEnvMatrixFinite(envmat))
		envmat = &ident;
	vehEnv1XformCore(envmat, envData, envXform, false, true, "env1pc");
}

void
CCustomCarEnvMapPipeline__Env2Xform_PC(RpAtomic *atomic,
	CustomEnvMapPipeMaterialData *envData, CustomEnvMapPipeAtomicData *atmEnvData, float *envXform)
{
	if(!envXform)
		return;
	if(!envData || !atmEnvData){
		envXform[0] = envXform[1] = 0.0f;
		return;
	}
	RwFrame *envFrame2 = atomic
		? (RpAtomicGetClump(atomic) ? RpClumpGetFrame(RpAtomicGetClump(atomic)) : RpAtomicGetFrame(atomic))
		: NULL;
	static RwMatrix ident2 = { {1,0,0}, 0, {0,1,0}, 0, {0,0,1}, 0, {0,0,0}, 0 };
	RwMatrix *envmat = envFrame2 ? RwFrameGetLTM(envFrame2) : NULL;
	if(!envmat || !vehEnvMatrixFinite(envmat))
		envmat = &ident2;
	vehEnv2XformCore(envmat, envData, atmEnvData, atomic, s_env2xformPcCache,
		envXform, true, "env2pc");
}

void
CCustomCarEnvMapPipeline__SetupEnv(RpAtomic *atomic, RwFrame *envframe, RwMatrix *frminv, RwMatrix *envmat)
{
	RpClump *clump;
	RwFrame *frame;

	if(!envmat)
		return;
	if(!atomic){
		RwMatrixSetIdentity(envmat);
		return;
	}
	clump = RpAtomicGetClump(atomic);
	if(s_setupEnv_lastobject != (clump ? (void*)clump : (void*)atomic) ||
	   s_setupEnv_lastfrm != envframe ||
	   s_setupEnv_lastrenderframe != RWSRCGLOBAL(renderFrame)){
		frame = clump ? RpClumpGetFrame(clump) : RpAtomicGetFrame(atomic);
		// A missing frame/LTM/inverse must not hand the previous object's
		// matrix (or a zeroed inverse) back through the cache: identity is
		// the defined no-transform fallback.
		RwMatrix *ltm = frame ? RwFrameGetLTM(frame) : NULL;
		if(ltm && frminv)
			RwMatrixMultiply(&s_setupEnv_lastmat, ltm, frminv);
		else
			RwMatrixSetIdentity(&s_setupEnv_lastmat);
		// A degenerate/huge source LTM can leave NaN/Inf in the product;
		// identity is the defined no-transform fallback (mirror buildingPipe).
		if(!vehEnvMatrixFinite(&s_setupEnv_lastmat)){
			RwMatrixSetIdentity(&s_setupEnv_lastmat);
			if(dbglog_throttle("inv_setupenv_veh"))
				dbglog("[VEHICLE] SetupEnv: non-finite env matrix -> identity");
		}

		s_setupEnv_lastobject = (clump ? (void*)clump : (void*)atomic);
		s_setupEnv_lastfrm = envframe;
		s_setupEnv_lastrenderframe = RWSRCGLOBAL(renderFrame);
	}
	*envmat = s_setupEnv_lastmat;
}

void
CCustomCarEnvMapPipeline__SetupSpec(RpAtomic *atomic, RwMatrix *specmat, RwV3d *specdir)
{
	if(specmat){
		RwFrame *specFrame = atomic ? RpAtomicGetFrame(atomic) : NULL;
		RwMatrix *specLTM = specFrame ? RwFrameGetLTM(specFrame) : NULL;
		if(specLTM && vehEnvMatrixFinite(specLTM))
			RwMatrixMultiply(specmat, specLTM, &carfx_view);
		else
			memset(specmat, 0, sizeof(RwMatrix));
		if(!vehEnvMatrixFinite(specmat))
			memset(specmat, 0, sizeof(RwMatrix));
	}
	if(specdir){
		*specdir = carfx_lightdir;
		if(!vehEnvFinite(specdir->x) || !vehEnvFinite(specdir->y) || !vehEnvFinite(specdir->z))
			*specdir = {0.0f, 1.0f, 0.0f};
	}
}

// ===========================================================================
// Vehicle reflection profile (reflection-modes unification)
// ---------------------------------------------------------------------------
// Same pattern as the water profile (WaterProfile / WaterOverrides in
// src/render/waterPipe.h): one POD per reflection quality preset plus a
// per-field override mask on top of it:
//
//     effective(field) = overridden ? user : profile[mode].field
//
// ResolveReflectionProfile() is the ONE resolution helper; it runs once per
// draw callback (EnvPBR and the legacy Env cb) and every env/reflection
// upload site reads the resolved copy instead of config or a literal.
//
// Modes (reflection quality/style presets):
//     0 OFF       reflection system off; the base BRDF still shades the car
//     1 SPECULAR  direct-light specular only: env/IBL terms off
//     2 BALANCED  half-strength env + IBL ambient, no glint
//     3 FULL      today's shipped defaults (default mode)
//
// Config interplay: the existing INI knobs are this profile's "user" layer
// (the kProfileKeys pattern of main.cpp's water block). A knob that differs
// from the FULL preset is a deliberate user setting, so it is pinned as an
// override; at the shipped defaults every compare is equal and FULL is
// bit-identical to the pre-profile code. A hidden reflectionOverrides=<hex>
// mask can pin fields whose INI value equals the preset (no INI key is wired
// to it yet - see the setters below).
// ===========================================================================

enum ReflectionMode {
	REFLECTION_MODE_OFF = 0,	// no env reflection, no IBL ambient
	REFLECTION_MODE_SPECULAR = 1,	// specular highlights only
	REFLECTION_MODE_BALANCED = 2,	// reduced env + IBL
	REFLECTION_MODE_FULL = 3		// today's shipped defaults
};


// FULL = today's shipped values (config defaults after the load-time clamps,
// plus this file's literals). Every other preset is a delta on it, so a field
// a preset does not mention keeps exact parity.
constexpr ReflectionProfile reflectionProfileFull()
{
	ReflectionProfile p = {};
	p.envIntensityRaw = 0.4f;	// vehEnvIntensity default 1.0 clamped to [0..0.4]
	p.envIntensityScale = 2.5f;	// [0..0.4] * 2.5 -> shader's [0..1] strength
	p.chromeEnvBoost = 1.0f;
	p.envFresnel = 0.4f;
	p.envPower = 20.0f;
	p.envShininessMult = 1.0f;
	p.envSpecularityMult = 1.0f;
	p.iblAmbientWeight = 0.5f;
	p.skyReflect = 0.6f;
	p.envGlint = 0.0f;
	p.chromeClearcoat = 0.6f;
	p.strengthMode = 1.0f;
	p.envFallback = 1.0f;
	p.envMask = 1.0f;
	p.wetEnv = 1.0f;
	p.chromeThreshold = 0.0f;
	p.chromeF0 = 0.56f;
	p.chromeGloss = 0.90f;
	p.chromeMetallic = 1.0f;
	return p;
}

constexpr ReflectionProfile reflectionProfileForMode(int mode)
{
	// Preset values for the six fields the debug menu's R6 fallback stages
	// (debugmenu_ui.cpp s_reflPresets) are kept identical there and here, so
	// replacing the fallback with this profile changes nothing on screen.
	ReflectionProfile p = reflectionProfileFull();
	switch(mode){
	case REFLECTION_MODE_OFF:
		// Reflection system fully off: every env/IBL term zero. The BRDF
		// material values stay, so paint and chrome keep their base shading
		// (F0=0 would render chrome black - the "broken output" this preset
		// must not produce).
		p.envIntensityRaw = 0.0f;
		p.chromeEnvBoost = 0.0f;
		p.envFresnel = 0.0f;
		p.iblAmbientWeight = 0.0f;
		p.skyReflect = 0.0f;
		p.envGlint = 0.0f;
		p.chromeClearcoat = 0.0f;
		p.envFallback = 0.0f;
		p.envMask = 0.0f;
		p.wetEnv = 0.0f;
		break;
	case REFLECTION_MODE_SPECULAR:
		// Low env coverage; the chrome specular response (F0/gloss/metallic
		// and the clearcoat lobe) is kept.
		p.envIntensityRaw = 0.10f;
		p.envFresnel = 0.15f;
		p.envPower = 64.0f;
		p.iblAmbientWeight = 0.15f;
		p.skyReflect = 0.15f;
		p.chromeThreshold = 1.5f;
		p.envGlint = 0.0f;
		break;
	case REFLECTION_MODE_BALANCED:
		p.envIntensityRaw = 0.25f;
		p.envFresnel = 0.30f;
		p.envPower = 32.0f;
		p.iblAmbientWeight = 0.35f;
		p.skyReflect = 0.35f;
		p.chromeClearcoat = 0.4f;
		break;
	case REFLECTION_MODE_FULL:
	default:
		break;
	}
	return p;
}

// Override slot IDs for the 19 fields (mask bit n = field n). Mirrors
// WaterProfileField: one bit per tunable, values come from the existing INI
// fields (no parallel storage).
enum ReflectionProfileField {
	REFLECTION_FIELD_ENV_INTENSITY_RAW = 0,
	REFLECTION_FIELD_ENV_INTENSITY_SCALE,
	REFLECTION_FIELD_CHROME_ENV_BOOST,
	REFLECTION_FIELD_ENV_FRESNEL,
	REFLECTION_FIELD_ENV_POWER,
	REFLECTION_FIELD_ENV_SHININESS_MULT,
	REFLECTION_FIELD_ENV_SPECULARITY_MULT,
	REFLECTION_FIELD_IBL_AMBIENT_WEIGHT,
	REFLECTION_FIELD_SKY_REFLECT,
	REFLECTION_FIELD_ENV_GLINT,
	REFLECTION_FIELD_CHROME_CLEARCOAT,
	REFLECTION_FIELD_STRENGTH_MODE,
	REFLECTION_FIELD_ENV_FALLBACK,
	REFLECTION_FIELD_ENV_MASK,
	REFLECTION_FIELD_WET_ENV,
	REFLECTION_FIELD_CHROME_THRESHOLD,
	REFLECTION_FIELD_CHROME_F0,
	REFLECTION_FIELD_CHROME_GLOSS,
	REFLECTION_FIELD_CHROME_METALLIC,
	REFLECTION_FIELD_COUNT
};

// Per-field overrides on top of a reflection preset (WaterOverrides mirror).
// `values` is filled from the existing config fields by
// ResolveReflectionProfile(); a field not set in `mask` has no meaning.
struct ReflectionOverrides {
	uint32_t mask;
	ReflectionProfile values;

	bool IsOverridden(ReflectionProfileField f) const
	{
		return (mask & (1u << (uint32_t)f)) != 0;
	}
	void SetOverride(ReflectionProfileField f, float v)
	{
		mask |= 1u << (uint32_t)f;
		switch(f){
		case REFLECTION_FIELD_ENV_INTENSITY_RAW:    values.envIntensityRaw = v; break;
		case REFLECTION_FIELD_ENV_INTENSITY_SCALE:  values.envIntensityScale = v; break;
		case REFLECTION_FIELD_CHROME_ENV_BOOST:     values.chromeEnvBoost = v; break;
		case REFLECTION_FIELD_ENV_FRESNEL:          values.envFresnel = v; break;
		case REFLECTION_FIELD_ENV_POWER:            values.envPower = v; break;
		case REFLECTION_FIELD_ENV_SHININESS_MULT:   values.envShininessMult = v; break;
		case REFLECTION_FIELD_ENV_SPECULARITY_MULT: values.envSpecularityMult = v; break;
		case REFLECTION_FIELD_IBL_AMBIENT_WEIGHT:   values.iblAmbientWeight = v; break;
		case REFLECTION_FIELD_SKY_REFLECT:          values.skyReflect = v; break;
		case REFLECTION_FIELD_ENV_GLINT:            values.envGlint = v; break;
		case REFLECTION_FIELD_CHROME_CLEARCOAT:     values.chromeClearcoat = v; break;
		case REFLECTION_FIELD_STRENGTH_MODE:        values.strengthMode = v; break;
		case REFLECTION_FIELD_ENV_FALLBACK:         values.envFallback = v; break;
		case REFLECTION_FIELD_ENV_MASK:             values.envMask = v; break;
		case REFLECTION_FIELD_WET_ENV:              values.wetEnv = v; break;
		case REFLECTION_FIELD_CHROME_THRESHOLD:     values.chromeThreshold = v; break;
		case REFLECTION_FIELD_CHROME_F0:            values.chromeF0 = v; break;
		case REFLECTION_FIELD_CHROME_GLOSS:         values.chromeGloss = v; break;
		case REFLECTION_FIELD_CHROME_METALLIC:      values.chromeMetallic = v; break;
		default: break;
		}
	}
	void ClearOverride(ReflectionProfileField f)
	{
		mask &= ~(1u << (uint32_t)f);
	}
	void ResetAll()
	{
		mask = 0;
		values = ReflectionProfile();
	}
};

static_assert(REFLECTION_FIELD_COUNT <= 32, "ReflectionOverrides mask is a uint32_t");

// Hidden mode/override state. main.cpp would parse
//   reflectionMode=<Off|Specular|Balanced|Full> and reflectionOverrides=<hex>
// and call the setters below (the waterStyle/waterOverrides pattern); no INI
// key is wired in this step, so the defaults keep FULL / empty overrides.
static int s_reflectionMode = REFLECTION_MODE_FULL;
static ReflectionOverrides s_reflectionOverrides = {};

void vehiclePipe_setReflectionMode(int mode)
{
	if(mode < REFLECTION_MODE_OFF) mode = REFLECTION_MODE_OFF;
	if(mode > REFLECTION_MODE_FULL) mode = REFLECTION_MODE_FULL;
	s_reflectionMode = mode;
}
int vehiclePipe_getReflectionMode(void)
{
	return s_reflectionMode;
}
void vehiclePipe_setReflectionOverrideMask(uint32_t mask)
{
	s_reflectionOverrides.mask = mask;
}
uint32_t vehiclePipe_getReflectionOverrideMask(void)
{
	return s_reflectionOverrides.mask;
}

// effective = preset with every overridden field replaced by its override
// value (mask bit n = ReflectionProfileField n). Field list mirrors
// ReflectionOverrides::SetOverride one to one.
static ReflectionProfile ApplyReflectionOverrides(ReflectionProfile p, const ReflectionOverrides &ov)
{
	#define REFLECTION_OVR(field, Field) \
		if(ov.IsOverridden(field)) p.Field = ov.values.Field;
	REFLECTION_OVR(REFLECTION_FIELD_ENV_INTENSITY_RAW,    envIntensityRaw)
	REFLECTION_OVR(REFLECTION_FIELD_ENV_INTENSITY_SCALE,  envIntensityScale)
	REFLECTION_OVR(REFLECTION_FIELD_CHROME_ENV_BOOST,     chromeEnvBoost)
	REFLECTION_OVR(REFLECTION_FIELD_ENV_FRESNEL,          envFresnel)
	REFLECTION_OVR(REFLECTION_FIELD_ENV_POWER,            envPower)
	REFLECTION_OVR(REFLECTION_FIELD_ENV_SHININESS_MULT,   envShininessMult)
	REFLECTION_OVR(REFLECTION_FIELD_ENV_SPECULARITY_MULT, envSpecularityMult)
	REFLECTION_OVR(REFLECTION_FIELD_IBL_AMBIENT_WEIGHT,   iblAmbientWeight)
	REFLECTION_OVR(REFLECTION_FIELD_SKY_REFLECT,          skyReflect)
	REFLECTION_OVR(REFLECTION_FIELD_ENV_GLINT,            envGlint)
	REFLECTION_OVR(REFLECTION_FIELD_CHROME_CLEARCOAT,     chromeClearcoat)
	REFLECTION_OVR(REFLECTION_FIELD_STRENGTH_MODE,        strengthMode)
	REFLECTION_OVR(REFLECTION_FIELD_ENV_FALLBACK,         envFallback)
	REFLECTION_OVR(REFLECTION_FIELD_ENV_MASK,             envMask)
	REFLECTION_OVR(REFLECTION_FIELD_WET_ENV,              wetEnv)
	REFLECTION_OVR(REFLECTION_FIELD_CHROME_THRESHOLD,     chromeThreshold)
	REFLECTION_OVR(REFLECTION_FIELD_CHROME_F0,            chromeF0)
	REFLECTION_OVR(REFLECTION_FIELD_CHROME_GLOSS,         chromeGloss)
	REFLECTION_OVR(REFLECTION_FIELD_CHROME_METALLIC,      chromeMetallic)
	#undef REFLECTION_OVR
	return p;
}

// The ONE resolution helper: preset[mode] + override mask, with the existing
// INI fields as the override values. Called once per draw callback; every
// consumer below reads the returned copy.
ReflectionProfile ResolveReflectionProfile()
{
	const ReflectionProfile full = reflectionProfileForMode(REFLECTION_MODE_FULL);
	const ReflectionProfile preset = reflectionProfileForMode(s_reflectionMode);
	ReflectionOverrides ov = s_reflectionOverrides;
	// Start every override slot from the FULL value so a hidden-mask bit for
	// a field without an INI knob still resolves to a sane constant.
	ov.values = full;
	if(config){
		ov.values.envIntensityRaw = config->vehEnvIntensity;
		ov.values.chromeEnvBoost = config->chromeEnvBoost;
		ov.values.envFresnel = config->envFresnel;
		ov.values.envPower = config->envPower;
		ov.values.envShininessMult = config->envShininessMult;
		ov.values.envSpecularityMult = config->envSpecularityMult;
		ov.values.iblAmbientWeight = config->pbrIblAmbientWeight;
		ov.values.envGlint = config->vehEnvGlint;
		ov.values.chromeClearcoat = config->chromeClearcoat;
		ov.values.strengthMode = config->vehEnvStrengthMode ? 1.0f : 0.0f;
		ov.values.envFallback = config->vehEnvFallback ? 1.0f : 0.0f;
		ov.values.envMask = config->vehEnvMask ? 1.0f : 0.0f;
		ov.values.wetEnv = config->vehWetEnv ? 1.0f : 0.0f;
		ov.values.chromeThreshold = config->vehChromeEnvThreshold;
		ov.values.chromeF0 = config->chromeF0;
		ov.values.chromeGloss = config->chromeGloss;
		ov.values.chromeMetallic = config->chromeMetallic;
		// Pin only the knobs the user moved away from the shipped values:
		// with a stock INI the selected preset is untouched, and with a
		// custom INI every reflection knob keeps working as before.
		#define REFLECTION_SEED(field, Field) \
			if(ov.values.Field != full.Field) ov.SetOverride(field, ov.values.Field)
		REFLECTION_SEED(REFLECTION_FIELD_ENV_INTENSITY_RAW,    envIntensityRaw);
		REFLECTION_SEED(REFLECTION_FIELD_CHROME_ENV_BOOST,     chromeEnvBoost);
		REFLECTION_SEED(REFLECTION_FIELD_ENV_FRESNEL,          envFresnel);
		REFLECTION_SEED(REFLECTION_FIELD_ENV_POWER,            envPower);
		REFLECTION_SEED(REFLECTION_FIELD_ENV_SHININESS_MULT,   envShininessMult);
		REFLECTION_SEED(REFLECTION_FIELD_ENV_SPECULARITY_MULT, envSpecularityMult);
		REFLECTION_SEED(REFLECTION_FIELD_IBL_AMBIENT_WEIGHT,   iblAmbientWeight);
		REFLECTION_SEED(REFLECTION_FIELD_ENV_GLINT,            envGlint);
		REFLECTION_SEED(REFLECTION_FIELD_CHROME_CLEARCOAT,     chromeClearcoat);
		REFLECTION_SEED(REFLECTION_FIELD_STRENGTH_MODE,        strengthMode);
		REFLECTION_SEED(REFLECTION_FIELD_ENV_FALLBACK,         envFallback);
		REFLECTION_SEED(REFLECTION_FIELD_ENV_MASK,             envMask);
		REFLECTION_SEED(REFLECTION_FIELD_WET_ENV,              wetEnv);
		REFLECTION_SEED(REFLECTION_FIELD_CHROME_THRESHOLD,     chromeThreshold);
		REFLECTION_SEED(REFLECTION_FIELD_CHROME_F0,            chromeF0);
		REFLECTION_SEED(REFLECTION_FIELD_CHROME_GLOSS,         chromeGloss);
		REFLECTION_SEED(REFLECTION_FIELD_CHROME_METALLIC,      chromeMetallic);
		#undef REFLECTION_SEED
	}
	ReflectionProfile p = ApplyReflectionOverrides(preset, ov);
	// Finite clamp: a corrupted/NaN override or INI value would poison every
	// constant derived from the profile (c3/c20/c28/c44/c22/c1). Non-finite
	// fields fall back to the FULL shipped preset; finite values unchanged.
	#define REFLECTION_FINITE(Field) \
		if(!vehEnvFinite(p.Field)) p.Field = full.Field;
	REFLECTION_FINITE(envIntensityRaw)
	REFLECTION_FINITE(envIntensityScale)
	REFLECTION_FINITE(chromeEnvBoost)
	REFLECTION_FINITE(envFresnel)
	REFLECTION_FINITE(envPower)
	REFLECTION_FINITE(envShininessMult)
	REFLECTION_FINITE(envSpecularityMult)
	REFLECTION_FINITE(iblAmbientWeight)
	REFLECTION_FINITE(skyReflect)
	REFLECTION_FINITE(envGlint)
	REFLECTION_FINITE(chromeClearcoat)
	REFLECTION_FINITE(strengthMode)
	REFLECTION_FINITE(envFallback)
	REFLECTION_FINITE(envMask)
	REFLECTION_FINITE(wetEnv)
	REFLECTION_FINITE(chromeThreshold)
	REFLECTION_FINITE(chromeF0)
	REFLECTION_FINITE(chromeGloss)
	REFLECTION_FINITE(chromeMetallic)
	#undef REFLECTION_FINITE
	if(!vehEnvFinite(p.EnvIntensity())){
		p.envIntensityRaw = full.envIntensityRaw;
		p.envIntensityScale = full.envIntensityScale;
	}
	return p;
}

// Legacy-callback view of the resolved profile (forward-declared at the top of
// the file so the PS2/Spec/Xbox/leeds/mobile callbacks, which precede the
// profile definition, can honor the same master knobs). Each caller resolves
// this ONCE per draw.
VehReflLegacyScalars vehResolveLegacyReflScalars(void)
{
	const ReflectionProfile refl = ResolveReflectionProfile();
	VehReflLegacyScalars s;
	s.envIntensity = refl.EnvIntensity();
	s.envShininessMult = refl.envShininessMult;
	s.envSpecularityMult = refl.envSpecularityMult;
	return s;
}

// Compile-time pin: FULL must return exactly today's literals (config
// defaults after the load-time clamps + this file's constants), so the
// default upload reproduces the pre-profile code. Both sides are written
// independently, so a drift on either fails the build.
#define REFLECTION_PROFILE_CHECK(field, literal) \
	static_assert(reflectionProfileForMode(REFLECTION_MODE_FULL).field == (literal), \
	              "reflection profile drift: FULL." #field)
REFLECTION_PROFILE_CHECK(envIntensityRaw, 0.4f);
REFLECTION_PROFILE_CHECK(envIntensityScale, 2.5f);
REFLECTION_PROFILE_CHECK(chromeEnvBoost, 1.0f);
REFLECTION_PROFILE_CHECK(envFresnel, 0.4f);
REFLECTION_PROFILE_CHECK(envPower, 20.0f);
REFLECTION_PROFILE_CHECK(envShininessMult, 1.0f);
REFLECTION_PROFILE_CHECK(envSpecularityMult, 1.0f);
REFLECTION_PROFILE_CHECK(iblAmbientWeight, 0.5f);
REFLECTION_PROFILE_CHECK(skyReflect, 0.6f);
REFLECTION_PROFILE_CHECK(envGlint, 0.0f);
REFLECTION_PROFILE_CHECK(chromeClearcoat, 0.6f);
REFLECTION_PROFILE_CHECK(strengthMode, 1.0f);
REFLECTION_PROFILE_CHECK(envFallback, 1.0f);
REFLECTION_PROFILE_CHECK(envMask, 1.0f);
REFLECTION_PROFILE_CHECK(wetEnv, 1.0f);
REFLECTION_PROFILE_CHECK(chromeThreshold, 0.0f);
REFLECTION_PROFILE_CHECK(chromeF0, 0.56f);
REFLECTION_PROFILE_CHECK(chromeGloss, 0.90f);
REFLECTION_PROFILE_CHECK(chromeMetallic, 1.0f);
#undef REFLECTION_PROFILE_CHECK

// Sampler tuple for one stage. The device is the authority: every guard and
// boundary below reads the live state first and writes only what differs.

// Release vehicle pipe caches on device reset
void ReleaseVehiclePipeCaches(void)
{
	// Env orientation frames are engine-heap RwFrame objects, not
	// D3DPOOL_DEFAULT resources: keep them across a device reset. Destroying
	// them here (and zeroing the inverses) left the env texture matrix
	// collapsed after Reset: s_vehiclePipeInitialized only re-runs Init on
	// pipe creation, PreRenderUpdate skipped the inverse refresh on a NULL
	// frame, and SetupEnv then multiplied the clump LTM by a zero inverse ->
	// envmat all zero -> constant env UVs (dark/black reflections).
	// PreRenderUpdate re-derives both inverses every frame; until then the
	// identity fallbacks keep the transform finite. Only the derived caches
	// are dropped.
	RwMatrixSetIdentity(&carfx_view);
	RwMatrixSetIdentity(&carfx_env1Inv);
	RwMatrixSetIdentity(&carfx_env2Inv);
	carfx_lightdir = RwV3d();
	s_vehiclePipeInitialized = false;

	// Reset the Env2Xform / Env2Xform_PC caches (shared core, one instance each)
	vehEnv2CacheReset(s_env2xformCache);
	vehEnv2CacheReset(s_env2xformPcCache);

	// Reset SetupEnv caches
	s_setupEnv_lastobject = NULL;
	s_setupEnv_lastfrm = NULL;
	s_setupEnv_lastrenderframe = 0;
	RwMatrixSetIdentity(&s_setupEnv_lastmat);

	// Device reset wipes every shader constant -> drop the frame-constant
	// upload cache so the next PBR callback re-sends its blocks.
	for(int i = 0; i < PBRC_COUNT; i++)
		s_pbrConstCache[i].valid = false;
	s_pbrConstUploads = 0;
	s_pbrConstReused = 0;

	// Texture-alpha classifier cache: a reset can recreate the D3D9 textures
	// (new pointer/format/size) under the same rw objects -> every entry
	// keyed on the old identities is stale.
	memset(s_vehAlphaCache, 0, sizeof(s_vehAlphaCache));

	// Per-mesh glass/trim receipt stashes hold material texture-name pointers
	// that a Reset/device swap can invalidate; drop them so the next draw
	// re-arms fresh. (Receipt budgets stay process-lifetime by design.)
	vehGlassInvalidateCaches();
}
