#include "skygfx.h"
#include "MemoryMgr.h"
#include "d3d9.h"
#include "d3d9types.h"
#include <time.h>
#include "neo.h"
#define _USE_MATH_DEFINES
#include <cmath>

#include <injector\injector.hpp>
#include <injector\hooking.hpp>
#include <injector\calling.hpp>
#include <injector\assembly.hpp>
#include <injector\utility.hpp>

enum eCamMode
{
	MODE_NONE = 0,
	MODE_TOPDOWN, //=1, 
	MODE_GTACLASSIC,// =2, 
	MODE_BEHINDCAR, //=3, 
	MODE_FOLLOWPED, //=4, 
	MODE_AIMING, //=5, 
	MODE_DEBUG, //=6, 
	MODE_SNIPER, //=7, 
	MODE_ROCKETLAUNCHER, //=8,
	MODE_MODELVIEW, //=9, 
	MODE_BILL, //=10, 
	MODE_SYPHON, //=11, 
	MODE_CIRCLE, //=12, 
	MODE_CHEESYZOOM, //=13, 
	MODE_WHEELCAM, //=14, 
	MODE_FIXED, //=15, 
	MODE_1STPERSON, //=16, 
	MODE_FLYBY, //=17, 
	MODE_CAM_ON_A_STRING, //=18,
	MODE_REACTION, //=19, 
	MODE_FOLLOW_PED_WITH_BIND, //=20, 
	MODE_CHRIS, //21
	MODE_BEHINDBOAT, //=22, 
	MODE_PLAYER_FALLEN_WATER, //=23, 
	MODE_CAM_ON_TRAIN_ROOF, //=24, 
	MODE_CAM_RUNNING_SIDE_TRAIN, //=25,
	MODE_BLOOD_ON_THE_TRACKS, //=26, 
	MODE_IM_THE_PASSENGER_WOOWOO, //=27, 
	MODE_SYPHON_CRIM_IN_FRONT,// =28, 
	MODE_PED_DEAD_BABY, //=29, 
	MODE_PILLOWS_PAPS, //=30, 
	MODE_LOOK_AT_CARS, //=31, 
	MODE_ARRESTCAM_ONE, //=32, 
	MODE_ARRESTCAM_TWO, //=33, 
	MODE_M16_1STPERSON, //=34, 
	MODE_SPECIAL_FIXED_FOR_SYPHON, //=35, 
	MODE_FIGHT_CAM, //=36, 
	MODE_TOP_DOWN_PED, //=37,
	MODE_LIGHTHOUSE, //=38
	MODE_SNIPER_RUNABOUT, //=39, 
	MODE_ROCKETLAUNCHER_RUNABOUT, //=40,
	MODE_1STPERSON_RUNABOUT, //=41,
	MODE_M16_1STPERSON_RUNABOUT, //=42,
	MODE_FIGHT_CAM_RUNABOUT, //=43,
	MODE_EDITOR, //=44,
	MODE_HELICANNON_1STPERSON, //= 45
	MODE_CAMERA, //46
	MODE_ATTACHCAM,  //47
	MODE_TWOPLAYER,
	MODE_TWOPLAYER_IN_CAR_AND_SHOOTING,
	MODE_TWOPLAYER_SEPARATE_CARS,	//50
	MODE_ROCKETLAUNCHER_HS,
	MODE_ROCKETLAUNCHER_RUNABOUT_HS,
	MODE_AIMWEAPON,
	MODE_TWOPLAYER_SEPARATE_CARS_TOPDOWN,
	MODE_AIMWEAPON_FROMCAR, //55
	MODE_DW_HELI_CHASE,
	MODE_DW_CAM_MAN,
	MODE_DW_BIRDY,
	MODE_DW_PLANE_SPOTTER,
	MODE_DW_DOG_FIGHT, //60
	MODE_DW_FISH,
	MODE_DW_PLANECAM1,
	MODE_DW_PLANECAM2,
	MODE_DW_PLANECAM3,
	MODE_AIMWEAPON_ATTACHED //65
};

typedef uintptr_t addr;

#define MAXSIZE 15
#define MINSIZE 4
#define DROPFVF (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2)
#define RAD2DEG(x) (180.0f*(x)/M_PI)

float scaling;
#define SC(x) ((int)((x)*scaling))

// debuggin
bool WaterDrops::sprayWater = false;
bool WaterDrops::sprayBlood = false;

float WaterDrops::ms_xOff, WaterDrops::ms_yOff;	// not quite sure what these are
WaterDrop WaterDrops::ms_drops[MAXDROPS];
int WaterDrops::ms_numDrops;
WaterDropMoving WaterDrops::ms_dropsMoving[MAXDROPSMOVING];
int WaterDrops::ms_numDropsMoving;

bool WaterDrops::ms_enabled;
bool WaterDrops::ms_movingEnabled;

int WaterDrops::ms_splashDuration = -1;

float WaterDrops::ms_distMoved, WaterDrops::ms_vecLen, WaterDrops::ms_rainStrength;
RwV3d WaterDrops::ms_vec;
RwV3d WaterDrops::ms_lastAt;
RwV3d WaterDrops::ms_lastPos;
RwV3d WaterDrops::ms_posDelta;

RwTexture *WaterDrops::ms_maskTex;
RwTexture *WaterDrops::ms_tex;
int WaterDrops::ms_fbWidth, WaterDrops::ms_fbHeight;
void *WaterDrops::ms_vertexBuf;
void *WaterDrops::ms_indexBuf;
VertexTex2 *WaterDrops::ms_vertPtr;
int WaterDrops::ms_numBatchedDrops;
int WaterDrops::ms_initialised;

extern IDirect3DDevice9 *&d3d9device;

// Splash rate-limit (wrap-safe GetTickCount). Non-rain splash sources
// (hydrant/fountain/particle hooks) can fire every frame near camera and keep
// ms_splashDuration pinned high, spawning ~30 moving drops/frame -> 700+ quads
// in sunny weather. Cooldown caps acceptance; burst cap limits accumulation.
static DWORD s_lastSplashAcceptMs = 0;
static DWORD s_lastSplashSpawnMs = 0;
static int s_splashDropsThisBurst = 0;
static DWORD s_splashBurstWindowMs = 0;
static int s_waterDropsSuppressed = 0;
static bool s_splashSpawnContext = false;

static bool NeoDropsLegacyFaithful(void)
{
	return config && config->legacyFaithful;
}

static DWORD NeoDropsTickDelta(DWORD now, DWORD then)
{
	return (DWORD)(now - then); // unsigned wrap-safe
}

// Water-drops GPU resource device identity (VB/IB + borrowed front-buffer
// raster). Mirrors the pipeline_shaders device-recreate seam: a lost-device
// window between two equal device pointers still triggers a release/re-init.
static IDirect3DDevice9 *s_neoDropsDevice = NULL;
static bool s_neoDropsDeviceLost = false;
void NeoWaterDropsReleaseDeviceResources(void);

static void
NeoDropsEnsureDeviceCurrent(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(dev == NULL){
		if(s_neoDropsDevice != NULL)
			s_neoDropsDeviceLost = true;
		return;
	}
	if(s_neoDropsDevice == NULL){
		s_neoDropsDevice = dev;
		return;
	}
	if(dev != s_neoDropsDevice || s_neoDropsDeviceLost){
		s_neoDropsDevice = dev;
		s_neoDropsDeviceLost = false;
		NeoWaterDropsReleaseDeviceResources();
		if(dbglog_first("neodrops_device_recreate"))
			dbglog("[NeoDrops] D3D9 device re-created - water-drop GPU resources released, re-init on next frame");
	}
}

short getCamMode()
{
	uchar activeCam = *((uint8*)&TheCamera + 0x59);
	uchar *cam;

	cam = (uint8*)&TheCamera + 0x174;
	cam += activeCam * 0x238;

	return *(short*)(cam + 0xC);
}

static uint32_t CCullZones__CamNoRain_A = (uint32_t)(0x72DDB0);
WRAPPER bool CCullZones__CamNoRain(void) { VARJMP(CCullZones__CamNoRain_A); }
static uint32_t CCullZones__PlayerNoRain_A = (uint32_t)(0x72DDC0);
WRAPPER bool CCullZones__PlayerNoRain(void) { VARJMP(CCullZones__PlayerNoRain_A); }
static uint32_t FindPlayerVehicle_A = (uint32_t)(0x56E0D0);
WRAPPER bool FindPlayerVehicle(uint32_t, uint8_t) { VARJMP(FindPlayerVehicle_A); }

struct CPad
{
	static CPad *GetPad(int);
	bool GetLookBehindForCar(void);
	bool GetLookLeft(void);
	bool GetLookRight(void);
};
static uint32_t GetPad_A = 0x53FB70;
WRAPPER CPad *CPad::GetPad(int id) { VARJMP(GetPad_A); }
static uint32_t GetLookBehindForCar_A = 0x53FE70;
WRAPPER bool CPad::GetLookBehindForCar(void) { VARJMP(GetLookBehindForCar_A); }
static uint32_t GetLookLeft_A = 0x53FDD0;
WRAPPER bool CPad::GetLookLeft(void) { VARJMP(GetLookLeft_A); }
static uint32_t GetLookRight_A = 0x53FE10;
WRAPPER bool CPad::GetLookRight(void) { VARJMP(GetLookRight_A); }

WRAPPER RwStream* RwStreamOpen(RwStreamType type, RwStreamAccessType accessType, const void* pData) { EAXJMP(0x7ECEF0); }
WRAPPER RwBool RwStreamFindChunk(RwStream* stream, RwUInt32 type, RwUInt32* lengthOut, RwUInt32* versionOut) { EAXJMP(0x7ED2D0); }
WRAPPER RwTexDictionary* RwTexDictionaryStreamRead(RwStream* stream) { EAXJMP(0x804C30); }
WRAPPER RwBool RwStreamClose(RwStream* stream, void* pData) { EAXJMP(0x7ECE20); }
WRAPPER RwTexDictionary* RwTexDictionarySetCurrent(RwTexDictionary* pDict) { EAXJMP(0x7F3A70); }
WRAPPER RwTexture* RwTextureRead(const char *name, const char *maskName) { EAXJMP(0x7F3AC0); }

typedef void(*voidfunc)(void);
#define INJECTRESET(x) \
	addr reset_call_##x; \
	void reset_hook_##x(void){ \
		((voidfunc)reset_call_##x)(); \
		WaterDrops::Reset(); \
	}

INJECTRESET(1)
INJECTRESET(2)
INJECTRESET(3)
INJECTRESET(4)
INJECTRESET(5)

void
hookWaterDrops()
{
	// Idempotent latch: a second install would overwrite the hook_back
	// originals and re-patch the same CALL sites (double dispatch / leaked
	// hook trampolines). Called once from main_hooks, latch keeps retries safe.
	static bool s_hookWaterDropsDone = false;
	if(s_hookWaterDropsDone)
		return;
	s_hookWaterDropsDone = true;

	static injector::hook_back<void(*)()> CMotionBlurStreaksRender;
	auto CMotionBlurStreaksRenderHook = []()
	{
		CMotionBlurStreaksRender.fun();
		if(neoTxd && config && config->neoWaterDrops){
			WaterDrops::Process();
			WaterDrops::Render();
		}
	}; CMotionBlurStreaksRender.fun = injector::MakeCALL(0x726AD0, static_cast<void(*)()>(CMotionBlurStreaksRenderHook), true).get();

	static injector::hook_back<void(__fastcall*)(void* _this, int edx, int id, RwV3d* point)> CAEFireAudioEntityAddAudioEvent;
	auto CAEFireAudioEntityAddAudioEventHook = [](void* _this, int edx, int id, RwV3d* point)
	{
		if(config && config->neoWaterDrops && point){
			RwV3d dist;
			RwV3dSub(&dist, point, &WaterDrops::ms_lastPos);
			if(RwV3dLength(&dist) <= 10.0f)
				WaterDrops::RegisterSplash(point, 20.0f, 20);
		}
		return CAEFireAudioEntityAddAudioEvent.fun(_this, edx, id, point);
	}; CAEFireAudioEntityAddAudioEvent.fun = injector::MakeCALL(0x4AAE2D, static_cast<void(__fastcall*)(void*, int, int, RwV3d*)>(CAEFireAudioEntityAddAudioEventHook), true).get(); //water_hydrant
	injector::MakeCALL(0x4AAE4B, static_cast<void(__fastcall*)(void*, int, int, RwV3d*)>(CAEFireAudioEntityAddAudioEventHook), true); //water_fountain
	injector::MakeCALL(0x4AAE69, static_cast<void(__fastcall*)(void*, int, int, RwV3d*)>(CAEFireAudioEntityAddAudioEventHook), true); //water_fnt_tme

	//FxManager_c::CreateFxSystem
	static injector::hook_back<void*(__fastcall*)(void*, int, char*, RwV3d*, RwMatrix*, char)> CreateFxSystem;
	auto CreateFxSystemHook = [](void* _this, int edx, char* name, RwV3d* point, RwMatrix* m, char flag) -> void*
	{
		if(config && config->neoWaterDrops && point){
			RwV3d dist;
			RwV3dSub(&dist, point, &WaterDrops::ms_lastPos);
			if(RwV3dLength(&dist) <= 10.0f)
				WaterDrops::RegisterSplash(point, 10.0f, 1);
		}
		return CreateFxSystem.fun(_this, edx, name, point, m, flag);
	};
	auto f = static_cast<void*(__fastcall*)(void*, int, char*, RwV3d*, RwMatrix*, char)>(CreateFxSystemHook);
	CreateFxSystem.fun = injector::MakeCALL(0x4A10C9, f, true).get();// "water_splash_big"
	injector::MakeCALL(0x4A1139, f, true); // "water_splash"
	injector::MakeCALL(0x4A11A9, f, true); // "water_splsh_sml"
	//injector::MakeCALL(0x68AEBA, f, true); // "water_swim"
	//injector::MakeCALL(0x68AF15, f, true); // "water_swim"
	//injector::MakeCALL(0x68AF66, f, true); // "water_swim"
	//injector::MakeCALL(0x68AFB3, f, true); // "water_swim"

	//AddParticle
	struct Fx_c {
		void* prt_blood;
		void* prt_boatsplash;
		void* prt_bubble;
		void* prt_cardebris;
		void* prt_collisionsmoke;
		void* prt_gunshell;
		void* prt_sand;
		void* prt_sand2;
		void* prt_smoke_huge;
		void* prt_smokeII_3_expand;
		void* prt_spark;
		void* prt_spark_2;
		void* prt_splash;
		void* prt_wake;
		void* prt_watersplash;
		void* prt_wheeldirt;
		void* prt_glass;
		//...
	};
	static Fx_c &g_fx = *(Fx_c*)0xA9AE00;
	static injector::hook_back<void*(__fastcall*)(void*, int, RwV3d*, RwV3d*, float, void*, float, float, float, unsigned char)> AddParticle;
	auto AddParticleHook = [](void* _this, int edx, RwV3d* position, RwV3d* velocity, float arg2, void* prtMult, float arg4, float brightness, float arg6, unsigned char arg7) -> void*
	{
		if(config && config->neoWaterDrops && position){
			RwV3d dist;
			RwV3dSub(&dist, position, &WaterDrops::ms_lastPos);
			float pd = 20.0f;
			bool isBlood = false;
			if(_this == g_fx.prt_blood) { pd = 5.0; isBlood = true; }
			else if(_this == g_fx.prt_boatsplash) { pd = 40.0; }
			else if(_this == g_fx.prt_splash) { pd = 15.0; }
			else if(_this == g_fx.prt_wake) { pd = 10.0; }
			else if(_this == g_fx.prt_watersplash) { pd = 30.0; }

			float len = RwV3dLength(&dist);
			if(len <= pd){
				// guard: 1/(len/2) was +inf when the particle sits on the camera
				// (len==0) -> float->int UB and an unbounded while(n--) loop.
				float amount = 2.0f / (len > 0.001f ? len : 0.001f);
				if(amount > 50.0f) amount = 50.0f;
				bool allow = true;
				if(!NeoDropsLegacyFaithful() && !isBlood){
					// Rate-limit non-blood particle splash fills (wrap-safe) so
					// fountains/boat spray can't keep saturating the screen in
					// sunny weather. Real contacts still show periodic bursts.
					static DWORD s_lastParticleSplashMs = 0;
					DWORD now = GetTickCount();
					if(s_lastParticleSplashMs != 0 && NeoDropsTickDelta(now, s_lastParticleSplashMs) < 150)
						allow = false;
					else if(WaterDrops::ms_numDropsMoving > 120)
						allow = false;
					else
						s_lastParticleSplashMs = now;
				}
				if(allow){
					bool prev = s_splashSpawnContext;
					s_splashSpawnContext = !isBlood;
					WaterDrops::FillScreenMoving(amount, isBlood);
					s_splashSpawnContext = prev;
				}
			}
		}
		return AddParticle.fun(_this, edx, position, velocity, arg2, prtMult, arg4, brightness, arg6, arg7);
	};
	auto f2 = static_cast<void*(__fastcall*)(void*, int, RwV3d*, RwV3d*, float, void*, float, float, float, unsigned char)>(AddParticleHook);
	//injector::MakeCALL(0x72AD55, f2, true); // "prt_splash"
	AddParticle.fun = injector::MakeCALL(0x7294A6, f2, true).get(); // "prt_watersplash"
	//injector::MakeCALL(0x6DE21A, f2, true); // "prt_splash"
	injector::MakeCALL(0x6DD6C5, f2, true); // "prt_boatsplash"
	injector::MakeCALL(0x6DD589, f2, true); // "prt_boatsplash"
	injector::MakeCALL(0x6C3ABE, f2, true); // "prt_wake"
	injector::MakeCALL(0x6C3939, f2, true); // "prt_watersplash"
	injector::MakeCALL(0x6AA86F, f2, true); // "prt_watersplash"
	injector::MakeCALL(0x68ADE2, f2, true); // "prt_wake"
	injector::MakeCALL(0x5E7649, f2, true); // "prt_watersplash"
	//injector::MakeCALL(0x5E74DC, f2, true); // "prt_splash"
	//injector::MakeCALL(0x5E37AF, f2, true); // "prt_splash"
	//injector::MakeCALL(0x5E3782, f2, true); // "prt_splash"
	injector::MakeCALL(0x49FEEE, f2, true); // "prt_boatsplash"
	//injector::MakeCALL(0x49F01F, f2, true); // "prt_blood"
	injector::MakeCALL(0x49EC92, f2, true); // "prt_blood"

	//chainsaw
	static injector::hook_back<void(__fastcall*)(void* _this, int edx, int eventID)> CAEPedWeaponAudioEntityAddAudioEvent;
	auto CAEPedWeaponAudioEntityAddAudioEventHook = [](void* _this, int edx, int eventID)
	{
		if(config && config->neoWaterDrops)
			WaterDrops::FillScreenMoving(1.0f, true);
		return CAEPedWeaponAudioEntityAddAudioEvent.fun(_this, edx, eventID);
	}; CAEPedWeaponAudioEntityAddAudioEvent.fun = injector::MakeCALL(0x61CD73, static_cast<void(__fastcall*)(void*, int, int)>(CAEPedWeaponAudioEntityAddAudioEventHook), true).get();

	//harvester
	static injector::hook_back<void(__cdecl*)(CEntity*)> WorldAdd;
	auto WorldAddHook = [](CEntity* entity)
	{
		WorldAdd.fun(entity);
		
		if(config && config->neoWaterDrops && entity){
			RwV3d dist;
			RwV3dSub(&dist, (RwV3d*)&entity->GetPosition(), &WaterDrops::ms_lastPos);
			if(RwV3dLength(&dist) <= 20.0f)
				WaterDrops::FillScreenMoving(0.5f, true);
		}
	};
	WorldAdd.fun = injector::MakeCALL(0x6A9BE2, static_cast<void(__cdecl*)(CEntity*)>(WorldAddHook), true).get();
}

void
WaterDrops::RegisterSplash(RwV3d* point, float distance, int duration)
{
	RwV3d dist;
	if(!point)
		return;
	RwV3dSub(&dist, point, &ms_lastPos);

	if(RwV3dLength(&dist) > distance)
		return;

	// legacyFaithful preserves original behavior (no cooldown/cap).
	if(NeoDropsLegacyFaithful()){
		ms_splashDuration = duration;
		return;
	}

	// Cooldown: hydrant/fountain/particle hooks can fire every frame near the
	// camera and keep resetting duration, which pins the splash spawn alive.
	// Accept at most one splash reset per 800ms; cap dwell to 8 frames.
	const DWORD kSplashCooldownMs = 800;
	DWORD now = GetTickCount();
	if(s_lastSplashAcceptMs != 0 && NeoDropsTickDelta(now, s_lastSplashAcceptMs) < kSplashCooldownMs){
		s_waterDropsSuppressed++;
		if(s_waterDropsSuppressed <= 16 && dbglog_throttle("waterdrops_suppress"))
			dbglog("[WaterDrops] suppressed splash reset (cooldown %ums suppressed=%d)", (unsigned)kSplashCooldownMs, s_waterDropsSuppressed);
		return;
	}
	s_lastSplashAcceptMs = now;
	int capped = duration;
	if(capped > 8) capped = 8;
	if(capped < 0) capped = 0;
	// Do not extend an already-active longer splash; prevents burst stacking.
	if(ms_splashDuration > 0 && capped <= ms_splashDuration)
		return;
	ms_splashDuration = capped;
}

void
WaterDrops::InitialiseRender(RwCamera *cam)
{
	(void)cam;
	srand(time(NULL));

	if(!d3d9device){
		dbglog("[NeoDrops] InitialiseRender: d3d9device is NULL");
		return;
	}

	// Defensive: if stale COM buffers survived (partial failure / lifecycle
	// retry), Release them before overwriting the globals (old path leaked the
	// old VB/IB on overwrite).
	if(ms_vertexBuf){
		((IDirect3DVertexBuffer9*)ms_vertexBuf)->Release();
		ms_vertexBuf = NULL;
	}
	if(ms_indexBuf){
		((IDirect3DIndexBuffer9*)ms_indexBuf)->Release();
		ms_indexBuf = NULL;
	}

	IDirect3DVertexBuffer9 *vbuf = NULL;
	IDirect3DIndexBuffer9 *ibuf = NULL;
	HRESULT hrv = d3d9device->CreateVertexBuffer(MAXDROPS * 4 * sizeof(VertexTex2), D3DUSAGE_WRITEONLY, DROPFVF, D3DPOOL_MANAGED, &vbuf, nullptr);
	HRESULT hri = FAILED(hrv) ? E_FAIL : d3d9device->CreateIndexBuffer(MAXDROPS * 6 * sizeof(short), D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ibuf, nullptr);
	if(FAILED(hrv) || vbuf == NULL || FAILED(hri) || ibuf == NULL){
		dbglog("[NeoDrops] InitialiseRender: VB/IB creation failed (hrv=%08X hri=%08X vb=%p ib=%p)",
			(unsigned)hrv, (unsigned)hri, (void*)vbuf, (void*)ibuf);
		if(vbuf) vbuf->Release();
		if(ibuf) ibuf->Release();
		return;
	}
	RwUInt16 *idx = NULL;
	if(FAILED(ibuf->Lock(0, 0, (void**)&idx, 0)) || idx == NULL){
		dbglog("[NeoDrops] InitialiseRender: IB lock failed");
		ibuf->Release();
		vbuf->Release();
		return;
	}
	for(int i = 0; i < MAXDROPS; i++){
		idx[i * 6 + 0] = i * 4 + 0;
		idx[i * 6 + 1] = i * 4 + 1;
		idx[i * 6 + 2] = i * 4 + 2;
		idx[i * 6 + 3] = i * 4 + 0;
		idx[i * 6 + 4] = i * 4 + 2;
		idx[i * 6 + 5] = i * 4 + 3;
	}
	ibuf->Unlock();

	// We'll use the postfx frontbuffer as raster. Created with a nil raster;
	// Render borrows pRasterFrontBuffer via a raw field store. If creation
	// fails, release the freshly created VB/IB (old code leaked both and
	// retried on the next Process, overwriting the globals).
	if(ms_tex == NULL){
		ms_tex = RwTextureCreate(nil);
		if(ms_tex == NULL){
			dbglog("[NeoDrops] InitialiseRender: RwTextureCreate failed");
			ibuf->Release();
			vbuf->Release();
			return;
		}
		ms_tex->filterAddressing = 0x3302;
	}

	// Publish only after every allocation succeeded.
	ms_vertexBuf = vbuf;
	ms_indexBuf = ibuf;
	ms_initialised = 1;
}

void
WaterDrops::Process()
{
	NeoDropsEnsureDeviceCurrent();
	// In case resolution changes
	if(!Scene.camera || !Scene.camera->frameBuffer){
		ms_enabled = false;
		ms_movingEnabled = false;
		return;
	}
	ms_fbWidth = Scene.camera->frameBuffer->width;
	ms_fbHeight = Scene.camera->frameBuffer->height;
	if(ms_fbWidth <= 0 || ms_fbHeight <= 0){
		ms_enabled = false;
		ms_movingEnabled = false;
		return;
	}
	scaling = ms_fbHeight / 480.0f;
	if(scaling <= 0.0f)
		scaling = 1.0f;

	if(!ms_initialised)
		InitialiseRender(Scene.camera);
	WaterDrops::CalculateMovement();
	WaterDrops::SprayDrops();
	WaterDrops::ProcessMoving();
	WaterDrops::Fade();
}

void
WaterDrops::CalculateMovement(void)
{
	RwMatrix *modelMatrix;
	RwFrame *camFrame = RwCameraGetFrame(Scene.camera);
	if(camFrame == NULL){
		ms_enabled = false;
		ms_movingEnabled = false;
		return;
	}
	modelMatrix = &camFrame->modelling;
	RwV3dSub(&ms_posDelta, &modelMatrix->pos, &ms_lastPos);
	ms_distMoved = RwV3dLength(&ms_posDelta);
	// RwV3d pos;
	// pos.x = (modelMatrix->at.x - ms_lastAt.x) * 10.0f;
	// pos.y = (modelMatrix->at.y - ms_lastAt.y) * 10.0f;
	// pos.z = (modelMatrix->at.z - ms_lastAt.z) * 10.0f;
	// ^ result unused for now
	ms_lastAt = modelMatrix->at;
	ms_lastPos = modelMatrix->pos;

	ms_vec.x = -RwV3dDotProduct(&modelMatrix->right, &ms_posDelta);
	ms_vec.y = RwV3dDotProduct(&modelMatrix->up, &ms_posDelta);
	ms_vec.z = RwV3dDotProduct(&modelMatrix->at, &ms_posDelta);
	RwV3dScale(&ms_vec, &ms_vec, 10.0f);
	ms_vecLen = sqrt(ms_vec.y*ms_vec.y + ms_vec.x*ms_vec.x);

	short mode = getCamMode();
	bool istopdown = mode == MODE_TOPDOWN || mode == MODE_TWOPLAYER_SEPARATE_CARS_TOPDOWN;
	bool carlookdirection = 0;
	if(mode == MODE_1STPERSON && FindPlayerVehicle(-1, 0)){
		CPad *p = CPad::GetPad(0);
		if(p && (p->GetLookBehindForCar() || p->GetLookLeft() || p->GetLookRight()))
			carlookdirection = 1;
	}
	ms_enabled = !istopdown && !carlookdirection;
	ms_movingEnabled = !istopdown && !carlookdirection;

	float c = modelMatrix->at.z;
	if(c > 1.0f) c = 1.0f;
	if(c < -1.0f) c = -1.0f;
	ms_rainStrength = RAD2DEG(acos(c));
}

// Not quite sure what to do with these two...

bool
WaterDrops::NoDrops(void)
{
	return CWeather__UnderWaterness > 0.339731634f ||
	       (CEntryExitManager__ms_exitEnterState && *CEntryExitManager__ms_exitEnterState != 0);
}

bool
WaterDrops::NoRain(void)
{
	return CCullZones__CamNoRain() || CCullZones__PlayerNoRain() ||
	       (CGame__currArea && *CGame__currArea != 0) || NoDrops();
	//	return CCullZones__CamNoRain() || CCullZones__PlayerNoRain() || CWeather__UnderWaterness > 0.0f || *CGame__currArea != 0 || *CEntryExitManager__ms_exitEnterState != 0;
}

WaterDrop*
WaterDrops::PlaceNew(float x, float y, float size, float ttl, bool fades, int R = 0xFF, int G = 0xFF, int B = 0xFF)
{
	WaterDrop *drop;
	int i;

	if(NoDrops())
		return NULL;

	for(i = 0, drop = ms_drops; i < MAXDROPS; i++, drop++)
		if(ms_drops[i].active == 0)
			goto found;
	return NULL;
found:
	ms_numDrops++;
	drop->x = x;
	drop->y = y;
	drop->size = size;
	drop->uvsize = (SC(MAXSIZE) - size + 1.0f) / (SC(MAXSIZE) - SC(MINSIZE) + 1.0f);
	drop->fades = fades;
	drop->active = 1;
	drop->r = R;
	drop->g = G;
	drop->b = B;
	drop->alpha = 0xFF;
	drop->time = 0.0f;
	drop->ttl = ttl;
	return drop;
}

void
WaterDrops::NewDropMoving(WaterDrop *drop)
{
	WaterDropMoving *moving;
	if(!drop)
		return;
	for(moving = ms_dropsMoving; moving < &ms_dropsMoving[MAXDROPSMOVING]; moving++)
		if(moving->drop == NULL)
			goto found;
	return;
found:
	ms_numDropsMoving++;
	moving->drop = drop;
	moving->dist = 0.0f;
}

void
WaterDrops::FillScreenMoving(float amount, bool isBlood = false)
{
	float x, y, time;
	WaterDrop *drop;

	if(ms_fbWidth <= 0 || ms_fbHeight <= 0)
		return;
	if(!config || (isBlood && !config->neoBloodDrops))
		return;
	// NaN/Inf/huge amount guard: the old float->int conversion of NaN/Inf was
	// UB and a huge n drove a near-unbounded while(n--) placement loop. All
	// shipped callers pass <= 50 (AddParticle clamps there); clamp to the same
	// ceiling so normal values are bit-identical.
	if(!(amount == amount) || amount <= 0.0f)
		return;
	if(amount > 50.0f)
		amount = 50.0f;
	float nf = (ms_vec.z <= 5.0f ? 1.0f : 1.5f)*amount*20.0f;
	if(!(nf == nf) || nf <= 0.0f)
		return;
	if(nf > MAXDROPS)
		nf = (float)MAXDROPS;
	int n = (int)nf;

	// Burst cap: prevent non-rain splash/particle sources from saturating the
	// moving-drop buffer (700+ quads) during sunny weather hook spam. Rain is
	// not marked as splash context and is unaffected.
	if(!NeoDropsLegacyFaithful() && s_splashSpawnContext && !isBlood && ms_numDropsMoving > 120){
		static int s_capLogCount = 0;
		static DWORD s_lastOverflowLogMs = 0;
		DWORD now = GetTickCount();
		if(s_capLogCount < 16 && (s_lastOverflowLogMs == 0 || NeoDropsTickDelta(now, s_lastOverflowLogMs) > 2000)){
			s_lastOverflowLogMs = now;
			s_capLogCount++;
			dbglog("[WaterDrops] moving-drop cap hit (moving=%d total=%d) throttling splash", ms_numDropsMoving, ms_numDrops);
		}
		return;
	}

	int sizeRange = SC(MAXSIZE) - SC(MINSIZE);
	if(sizeRange <= 0)
		sizeRange = 1;

	while(n--)
		if(ms_numDrops < MAXDROPS && ms_numDropsMoving < MAXDROPSMOVING){
			x = rand() % ms_fbWidth;
			y = rand() % ms_fbHeight;
			time = rand() % sizeRange + SC(MINSIZE);
			if(!isBlood)
				drop = PlaceNew(x, y, time, 2000.0f, 1);
			else
				drop = PlaceNew(x, y, time, 2000.0f, 1, 0xFF, 0x00, 0x00);
			if(drop)
				NewDropMoving(drop);
		}
}

void
WaterDrops::SprayDrops(void)
{
	static int ndrops[] = {
		125, 250, 500, 1000, 1000,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0
	};

	// Normal rain path (weather-driven) - keep behavior intact.
	if(!NoRain() && CWeather__Rain != 0.0f && ms_enabled){
		int tmp = 180.0f - ms_rainStrength;
		if(tmp < 40) tmp = 40;
		FillScreenMoving((tmp - 40.0f) / 150.0f * CWeather__Rain * 0.5f);
	}
	if(sprayWater)
		FillScreenMoving(0.5f, false);
	if(sprayBlood)
		FillScreenMoving(0.5f, true);
	if(ms_splashDuration >= 0){
		if(ms_numDrops < MAXDROPS){
			if(NeoDropsLegacyFaithful()){
				//if(isIII()){
				//	if(ms_splashObject){
				//	RwV3d dist;
				//		RwV3dSub(&dist, &ms_splashObject->matrix.matrix.pos, &ms_lastPos);
				//		int n = ndrops[ms_splashDuration] * (1.0f - (RwV3dLength(&dist) - 5.0f) / 15.0f);
				//		while(n--)
				//			if(ms_numDrops < MAXDROPS){
				//				float x = rand() % ms_fbWidth;
				//				float y = rand() % ms_fbHeight;
				//				float time = rand() % (SC(MAXSIZE) - SC(MINSIZE)) + SC(MINSIZE);
				//				PlaceNew(x, y, time, 10000.0f, 0);
				//			}
				//	}else
				//		FillScreenMoving(1.0f);
				//}else
				FillScreenMoving(1.0f); // VC does STRANGE things here
			}else{
				// Rate-limit splash spawns (wall-clock, wrap-safe) and cap burst
				// so one accepted splash can't saturate the 2000-drop buffer in
				// sunny weather (hydrant/fountain/water-splash hook spam).
				DWORD now = GetTickCount();
				const DWORD kSplashSpawnIntervalMs = 120;
				const int kSplashMaxActive = 120;
				const int kSplashBurstMaxDrops = 80;
				if(s_splashBurstWindowMs == 0 || NeoDropsTickDelta(now, s_splashBurstWindowMs) > 1000){
					s_splashBurstWindowMs = now;
					s_splashDropsThisBurst = 0;
				}
				if((s_lastSplashSpawnMs == 0 || NeoDropsTickDelta(now, s_lastSplashSpawnMs) >= kSplashSpawnIntervalMs)
				   && ms_numDropsMoving < kSplashMaxActive
				   && s_splashDropsThisBurst < kSplashBurstMaxDrops){
					s_lastSplashSpawnMs = now;
					s_splashDropsThisBurst += 20; // approx drops per FillScreenMoving(1.0)
					bool prev = s_splashSpawnContext;
					s_splashSpawnContext = true;
					FillScreenMoving(1.0f);
					s_splashSpawnContext = prev;
				}
			}
		}
		ms_splashDuration--;
	}
}

void
WaterDrops::NewTrace(WaterDropMoving *moving)
{
	if(moving && moving->drop && ms_numDrops < MAXDROPS){
		moving->dist = 0.0f;
		PlaceNew(moving->drop->x, moving->drop->y, SC(MINSIZE), 500.0f, 1, moving->drop->r, moving->drop->g, moving->drop->b);
	}
}

void
WaterDrops::MoveDrop(WaterDropMoving *moving)
{
	WaterDrop *drop = moving->drop;
	if(!ms_movingEnabled)
		return;
	if(!drop->active){
		moving->drop = NULL;
		ms_numDropsMoving--;
		return;
	}
	if(ms_vec.z <= 0.0f || ms_distMoved <= 0.3f)
		return;

	short mode = getCamMode();
	if(ms_vecLen <= 0.5f || mode == MODE_1STPERSON){
		// movement out of center 
		float d = ms_vec.z*0.2f;
		float dx, dy, sum;
		dx = drop->x - ms_fbWidth * 0.5f + ms_vec.x;
		if(mode == MODE_1STPERSON)
			dy = drop->y - ms_fbHeight * 1.2f - ms_vec.y;
		else
			dy = drop->y - ms_fbHeight * 0.5f - ms_vec.y;
		sum = fabs(dx) + fabs(dy);
		if(sum >= 0.001f){
			dx *= (1.0 / sum);
			dy *= (1.0 / sum);
		}
		moving->dist += d;
		if(moving->dist > 20.0f)
			NewTrace(moving);
		drop->x += dx * d;
		drop->y += dy * d;
	}else{
		// movement when camera turns
		moving->dist += ms_vecLen;
		if(moving->dist > 20.0f)
			NewTrace(moving);
		drop->x -= ms_vec.x;
		drop->y += ms_vec.y;
	}

	if(drop->x < 0.0f || drop->y < 0.0f ||
		drop->x > ms_fbWidth || drop->y > ms_fbHeight){
		moving->drop = NULL;
		ms_numDropsMoving--;
	}
}

void
WaterDrops::ProcessMoving(void)
{
	WaterDropMoving *moving;
	if(!ms_movingEnabled)
		return;
	for(moving = ms_dropsMoving; moving < &ms_dropsMoving[MAXDROPSMOVING]; moving++)
		if(moving->drop)
			MoveDrop(moving);
}

void
WaterDrop::Fade(void)
{
	int delta = CTimer__ms_fTimeStep * 1000.0f / 50.0f;
	this->time += delta;
	if(this->time >= this->ttl){
		WaterDrops::ms_numDrops--;
		this->active = 0;
	}else if(this->fades)
		this->alpha = 255 - time / ttl * 255;
}

void
WaterDrops::Fade(void)
{
	WaterDrop *drop;
	for(drop = &ms_drops[0]; drop < &ms_drops[MAXDROPS]; drop++)
		if(drop->active)
			drop->Fade();
}

void
WaterDrops::AddToRenderList(WaterDrop *drop)
{
	static float xy[] = {
		-1.0f, -1.0f, -1.0f,  1.0f,
		1.0f,  1.0f,  1.0f, -1.0f
	};
	static float uv[] = {
		0.0f, 0.0f, 0.0f, 1.0f,
		1.0f, 1.0f, 1.0f, 0.0f
	};
	int i;
	float scale;

	float u1_1, u1_2;
	float v1_1, v1_2;
	float tmp;

	// VB holds exactly MAXDROPS quads; never write past it even if the drop
	// counters ever drift (each call writes 4 vertices).
	if(drop == NULL || ms_vertPtr == NULL || ms_numBatchedDrops >= MAXDROPS)
		return;

	tmp = drop->uvsize*(300.0f - 40.0f) + 40.0f;
	u1_1 = drop->x + ms_xOff - tmp;
	v1_1 = drop->y + ms_yOff - tmp;
	u1_2 = drop->x + ms_xOff + tmp;
	v1_2 = drop->y + ms_yOff + tmp;
	u1_1 = (u1_1 <= 0.0f ? 0.0f : u1_1) / CPostEffects::pRasterFrontBuffer->width;
	v1_1 = (v1_1 <= 0.0f ? 0.0f : v1_1) / CPostEffects::pRasterFrontBuffer->height;
	u1_2 = (u1_2 >= ms_fbWidth ? ms_fbWidth : u1_2) / CPostEffects::pRasterFrontBuffer->width;
	v1_2 = (v1_2 >= ms_fbHeight ? ms_fbHeight : v1_2) / CPostEffects::pRasterFrontBuffer->height;

	scale = drop->size * 0.5f;

	for(i = 0; i < 4; i++){
		ms_vertPtr->x = drop->x + xy[i * 2] * scale + ms_xOff;
		ms_vertPtr->y = drop->y + xy[i * 2 + 1] * scale + ms_yOff;
		ms_vertPtr->z = 0.0f;
		ms_vertPtr->rhw = 1.0f;
		ms_vertPtr->emissiveColor = D3DCOLOR_ARGB(drop->alpha, drop->r, drop->g, drop->b);
		ms_vertPtr->u0 = uv[i * 2];
		ms_vertPtr->v0 = uv[i * 2 + 1];
		ms_vertPtr->u1 = i >= 2 ? u1_2 : u1_1;
		ms_vertPtr->v1 = i % 3 == 0 ? v1_2 : v1_1;
		ms_vertPtr++;
	}
	ms_numBatchedDrops++;
}

void
WaterDrops::Render(void)
{
	NeoDropsEnsureDeviceCurrent();
	if(d3d9device == NULL)
		return;
	bool nofirstperson = FindPlayerVehicle(-1, 0) == 0 && getCamMode() == MODE_1STPERSON;
	if(!ms_enabled || ms_numDrops <= 0 || nofirstperson || CCutsceneMgr__ms_running)
		return;

	//when you put camera underwater, droplets disappear instantly instead of fading out
	if(NoDrops()){
		Clear();
		return;
	}

	// Guard all GPU/texture dependencies before AddToRenderList derefs the
	// front-buffer raster dims and before vbuf/ms_tex/ms_maskTex are used.
	if(!ms_initialised || !ms_vertexBuf || !ms_indexBuf || !ms_tex || !ms_maskTex ||
	   !CPostEffects::pRasterFrontBuffer ||
	   CPostEffects::pRasterFrontBuffer->width <= 0 || CPostEffects::pRasterFrontBuffer->height <= 0){
		if(dbglog_throttle("neodrops_skip"))
			dbglog("[NeoDrops] render skipped: init=%d vb=%p ib=%p tex=%p mask=%p fb=%p %dx%d",
				ms_initialised, ms_vertexBuf, ms_indexBuf, (void*)ms_tex, (void*)ms_maskTex,
				(void*)CPostEffects::pRasterFrontBuffer,
				CPostEffects::pRasterFrontBuffer ? CPostEffects::pRasterFrontBuffer->width : 0,
				CPostEffects::pRasterFrontBuffer ? CPostEffects::pRasterFrontBuffer->height : 0);
		return;
	}

	IDirect3DVertexBuffer9 *vbuf = (IDirect3DVertexBuffer9*)ms_vertexBuf;
	ms_vertPtr = NULL;
	HRESULT lockHr = vbuf->Lock(0, 0, (void**)&ms_vertPtr, 0);
	if(FAILED(lockHr) || ms_vertPtr == NULL){
		ms_vertPtr = NULL;
		if(dbglog_throttle("neodrops_lock"))
			dbglog("[NeoDrops] render skipped: VB lock failed hr=0x%08X", (unsigned)lockHr);
		return;
	}
	ms_numBatchedDrops = 0;
	for(WaterDrop *drop = &ms_drops[0]; drop < &ms_drops[MAXDROPS]; drop++)
		if(drop->active)
			AddToRenderList(drop);
	vbuf->Unlock();
	ms_vertPtr = NULL;

	ms_tex->raster = CPostEffects::pRasterFrontBuffer;
	CPostEffects::UpdateFrontBuffer();

	// Three-layer save of SRC/DESTBLEND BEFORE any state write in this pass
	// (incl. DefinedState — if it re-canonicalises blend we still restore the
	// true pre-entry values). This pass writes SRC/DEST at L2 only and
	// historically never restored them: pending==applied at the leaked value
	// makes the next RwD3D9SetRenderState to that value a no-op, and a
	// pending!=applied pair flushes the leak straight back over any raw
	// restore (see postfx.cpp Save/RestoreRawGeomStates). Pre-seeded, never bare.
	RwUInt32 savedSrcRw = rwBLENDSRCALPHA, savedDstRw = rwBLENDINVSRCALPHA;
	DWORD savedSrcDrv = D3DBLEND_SRCALPHA, savedDstDrv = D3DBLEND_INVSRCALPHA;
	DWORD savedSrcDev = D3DBLEND_SRCALPHA, savedDstDev = D3DBLEND_INVSRCALPHA;
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &savedSrcRw);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &savedDstRw);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &savedSrcDrv);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &savedDstDrv);
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &savedSrcDev);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &savedDstDev);
	}

	DefinedState();
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, 0);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, 0);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, 0);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)1);

	RwD3D9SetTexture(ms_maskTex, 0);
	RwD3D9SetTexture(ms_tex, 1);

	RwD3D9SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
	RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
	RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
	RwD3D9SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
	RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_TEXTURE);
	RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
	RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_TEXTURE);
	RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATE);
	RwD3D9SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	RwD3D9SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);

	RwD3D9SetFVF(DROPFVF);
	RwD3D9SetStreamSource(0, vbuf, 0, sizeof(VertexTex2));
	RwD3D9SetIndices(ms_indexBuf);
	RwD3D9DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, ms_numBatchedDrops * 4, 0, ms_numBatchedDrops * 2);

	// Breadcrumb for the outdoor-occluder repro: proves the overlay was LIVE
	// this frame and which front-buffer dims it sampled/aliased.
	if(dbglog_throttle("waterdrops"))
		dbglog("[WATERDROPS] overlay drew %d quads, frontBuffer raster=%p %dx%d",
			ms_numBatchedDrops, (void*)CPostEffects::pRasterFrontBuffer,
			CPostEffects::pRasterFrontBuffer ? CPostEffects::pRasterFrontBuffer->width : 0,
			CPostEffects::pRasterFrontBuffer ? CPostEffects::pRasterFrontBuffer->height : 0);

	RwD3D9SetTexture(NULL, 0);
	RwD3D9SetTexture(NULL, 1);
	RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	DefinedState();

	// Blend restore AFTER DefinedState so these values win on overlap
	// (same ordering rule as postfx ReStore). L1 rw cache (rw-domain value),
	// L2 driver pending (D3D domain — must re-sync or the next flush re-leaks),
	// L3 raw device (authoritative).
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)savedSrcRw);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)savedDstRw);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, savedSrcDrv);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, savedDstDrv);
	if(d3d9device){
		d3d9device->SetRenderState(D3DRS_SRCBLEND, savedSrcDev);
		d3d9device->SetRenderState(D3DRS_DESTBLEND, savedDstDev);
	}

	RwRenderStateSet(rwRENDERSTATEFOGENABLE, 0);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)1);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)1);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)0);
}

/////////////////
void
WaterDrops::FillScreen(int n)
{
	float x, y, time;
	WaterDrop *drop;

	if(!ms_initialised || ms_fbWidth <= 0 || ms_fbHeight <= 0)
		return;
	if(n > MAXDROPS) n = MAXDROPS;
	int sizeRange = SC(MAXSIZE) - SC(MINSIZE);
	if(sizeRange <= 0)
		sizeRange = 1;
	Clear();	// resets drops + moving list/count together (stale moving ptr fix)
	for(drop = &ms_drops[0]; drop < &ms_drops[MAXDROPS]; drop++){
		drop->active = 0;
		if(drop < &ms_drops[n]){
			x = rand() % ms_fbWidth;
			y = rand() % ms_fbHeight;
			time = rand() % sizeRange + SC(MINSIZE);
			PlaceNew(x, y, time, 2000.0f, 1);
		}
	}
}

void
WaterDrops::Clear(void)
{
	WaterDrop *drop;
	for(drop = &ms_drops[0]; drop < &ms_drops[MAXDROPS]; drop++)
		drop->active = 0;
	ms_numDrops = 0;
	// Clear the moving list too: it holds raw WaterDrop* into ms_drops. The
	// old Clear only deactivated the drops, so entries stayed non-NULL (and
	// ms_numDropsMoving drifted) whenever ProcessMoving was gated off
	// (!ms_movingEnabled), permanently consuming moving slots.
	WaterDropMoving *moving;
	for(moving = ms_dropsMoving; moving < &ms_dropsMoving[MAXDROPSMOVING]; moving++)
		moving->drop = NULL;
	ms_numDropsMoving = 0;
}

void
WaterDrops::Reset(void)
{
	Clear();
	ms_splashDuration = -1;
	s_lastSplashAcceptMs = 0;
	s_lastSplashSpawnMs = 0;
	s_splashDropsThisBurst = 0;
	s_splashBurstWindowMs = 0;
	s_waterDropsSuppressed = 0;
	s_splashSpawnContext = false;
}

// Device Reset / device-recreate cleanup (called from ReleaseNeoCarPipeResources
// via postfx OnDeviceReset, before IDirect3DDevice9::Reset). Releases the two
// COM buffers and detaches the borrowed front-buffer raster from ms_tex;
// Process re-initialises the pair lazily on the next frame.
void
NeoWaterDropsReleaseDeviceResources(void)
{
	if(WaterDrops::ms_vertexBuf){
		((IDirect3DVertexBuffer9*)WaterDrops::ms_vertexBuf)->Release();
		WaterDrops::ms_vertexBuf = NULL;
	}
	if(WaterDrops::ms_indexBuf){
		((IDirect3DIndexBuffer9*)WaterDrops::ms_indexBuf)->Release();
		WaterDrops::ms_indexBuf = NULL;
	}
	// ms_tex is an engine-lifetime RwTexture created with a nil raster; Render
	// borrows pRasterFrontBuffer via a raw field store (no AddRef), so clear
	// the borrowed pointer (do NOT RwTextureDestroy here: it would free a
	// raster it does not own).
	if(WaterDrops::ms_tex)
		WaterDrops::ms_tex->raster = NULL;
	WaterDrops::ms_vertPtr = NULL;
	WaterDrops::ms_numBatchedDrops = 0;
	WaterDrops::ms_initialised = 0;
	s_neoDropsDevice = NULL;
	s_neoDropsDeviceLost = false;
}
