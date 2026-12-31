#pragma once

class CEntity;
class CBaseModelInfo;
CBaseModelInfo *GetModelInfo(CEntity *e);

struct CVector
{
	float x, y, z;
	
	CVector() : x(0), y(0), z(0) {}
	CVector(float _x, float _y, float _z) : x(_x), y(_y), z(_z) {}
	
	CVector operator-(const CVector &v) const { return CVector(x - v.x, y - v.y, z - v.z); }
	CVector operator+(const CVector &v) const { return CVector(x + v.x, y + v.y, z + v.z); }
	CVector operator*(float s) const { return CVector(x * s, y * s, z * s); }
	
	float Magnitude() const { return sqrtf(x*x + y*y + z*z); }
};

struct CVector2D
{
	float x, y;
};

struct CMatrix
{
	RwMatrix matrix;
	RwMatrix *pMatrix;
	int haveRwMatrix;
};


struct CBoundingBox
{
	CVector min;
	CVector max;
};

struct CBoundingSphere
{
	CVector center;
	float radius;
};

struct CColModel
{
	CBoundingBox box;
	CBoundingSphere sphere;
	char flags;
	char allocationFlag;
	void *colData;
};

class CBaseModelInfo
{
public:
	void	*vtable;
	uint32	m_hashKey;
	uint16	m_numRefs;
	int16	m_texDict;
	uint8	m_alpha;
	uint8	m_numOf2dEffects;
	uint16	m_first2dEffect;
	uint16	m_dynamicIndex;
	uint16	m_flags;

	uint16	GetHasBeenPreRendered(void) { return m_flags & (1<<0); }
	uint16	GetDrawLast(void) { return m_flags & (1<<1); }
	uint16	GetDrawAdditive(void) { return m_flags & (1<<2); }
	uint16	GetDontWriteZ(void) { return m_flags & (1<<3); }
	uint16	GetNoShadows(void) { return m_flags & (1<<4); }
	uint16	GetIsLod(void) { return m_flags & (1<<5); }
	uint16	GetDoBackfaceCulling(void) { return m_flags & (1<<6); }
	uint16	GetOwnsColModel(void) { return m_flags & (1<<7); }

	CColModel	*pColModel;
	float	fLodDistanceUnscaled;
	RwObject	*pRwObject;
};
static_assert(sizeof(CBaseModelInfo) == 0x20, "Wrong size: CBaseModelInfo");


struct CSimpleTransform
{
	CVector pos;
	float angle;
};

struct CPlaceable
{
	void *vtable;
	CSimpleTransform placement;
	CMatrix *m_pCoords;
	CVector GetPosition(void){
		if(m_pCoords)
			return *(CVector*)&m_pCoords->matrix.pos;
		else
			return placement.pos;
	}
};

class CEntity : public CPlaceable
{
public:
	RwObject *m_pRWObject;
	uint32 m_flags;
	uint16 RandomSeed;
	uint16 m_nModelIndex;
	void *pReferences;
	void *m_pLastRenderedLink;
	uint16 m_nScanCode;
	uint8 m_iplIndex;
	uint8 m_areaCode;
	CEntity *m_pLod;
	uint8 numLodChildren;
	uint8 numLodChildrenRendered;
	uint8 nType : 3;
	uint8 nStatus : 5;

	void GetBoundCentre(CVector *v);
	float GetBoundRadius(void) { return GetModelInfo(this)->pColModel->sphere.radius; }
	bool GetIsOnScreen(void);
	bool GetIsOnScreen_orig(void);
	bool GetIsOnScreen_Streaming(void);
	bool IsEntityOccluded(void);
};
static_assert(sizeof(CEntity) == 0x38, "Wrong size: CEntity");

enum eEntityType
{

	ENTITY_TYPE_NOTHING,
	ENTITY_TYPE_BUILDING,
	ENTITY_TYPE_VEHICLE,
	ENTITY_TYPE_PED,
	ENTITY_TYPE_OBJECT,
	ENTITY_TYPE_DUMMY,
	ENTITY_TYPE_NOTINPOOLS
};

class CVisibilityPlugins
{
public:
	typedef void	(*VisibilityCallback)(void*, float);
	struct AlphaObjectInfo
	{
		void*	pObject;
		VisibilityCallback callback;
		float	fCompareValue;
	};

	static CLinkList<AlphaObjectInfo> &m_alphaList;
	static CLinkList<AlphaObjectInfo> &m_alphaBoatAtomicList;
	static CLinkList<AlphaObjectInfo> &m_alphaEntityList;
	static CLinkList<AlphaObjectInfo> &m_alphaUnderwaterEntityList;
	static CLinkList<AlphaObjectInfo> &m_alphaReallyDrawLastList;

	static void RenderFadingBuildings(void);
	static uint16 CVisibilityPlugins::GetUserValue(RpAtomic *atm);
};

struct CCamera : CPlaceable
{
};

CPlaceable *FindPlayerPed(int);

extern float &CTimer__ms_fTimeStep;
extern CCamera &TheCamera;
extern float &CWeather__Rain;
extern float& CWeather__Wind;
extern CVector& CWeather__WindDir;
extern float &CWeather__UnderWaterness;
extern bool &CCutsceneMgr__ms_running;
extern bool &CMenuManager__m_bMenuActive;
extern int &CMenuManager__m_PrefsBrightness;
extern int* CGame__currArea;
extern int* CEntryExitManager__ms_exitEnterState;

struct CustomEnvMapPipeMaterialData
{
	int8 scaleX;
	int8 scaleY;
	int8 transScaleX;
	int8 transScaleY;
	int8 shininess;
	uint8 pad3;
	uint16 renderFrameCounter;
	RwTexture *texture;

	float GetScaleX(void) { return scaleX/8.0f; }
	float GetScaleY(void) { return scaleY/8.0f; }
	float GetTransScaleX(void) { return transScaleX/8.0f; }
	float GetTransScaleY(void) { return transScaleY/8.0f; }
	float GetShininess(void) { return shininess/255.0f; }
};

struct CustomEnvMapPipeAtomicData
{
	float trans;
	float posx;
	float posy;

	void *operator new(size_t size);
};
CustomEnvMapPipeAtomicData *CCustomCarEnvMapPipeline__AllocEnvMapPipeAtomicData(RpAtomic *atomic);

struct CustomSpecMapPipeMaterialData
{
	float specularity;
	RwTexture *texture;
};

struct PsGlobalType
{
	HWND	window;
	DWORD	instance;
	DWORD	fullscreen;
	DWORD	lastMousePos_X;
	DWORD	lastMousePos_Y;
	DWORD	unk;
	DWORD	diInterface;
	DWORD	diMouse;
	void*	diDevice1;
	void*	diDevice2;
};

struct RsGlobalType
{
	DWORD			AppName;
	DWORD			MaximumWidth;
	DWORD			MaximumHeight;
	DWORD			frameLimit;
	DWORD			quit;
	PsGlobalType*	ps;
	void*			keyboard;
	void*			mouse;
	void*			pad;
};

struct GlobalScene
{
	RpWorld *world;
	RwCamera *camera;
};
extern GlobalScene &Scene;

struct Imf
{
	float zScreenNear;
	float recipZ;
	RwRaster *frontBuffer;
	int width;
	int height;
	float umin;
	float vmin;
	float umax;
	float vmax;
	RwD3D9Vertex triangle_verts[3];
	float tri_umin;
	float tri_umax;
	float tri_vmin;
	float tri_vmax;
	RwD3D9Vertex quad_verts[4];
};

void DefinedState(void);

double CTimeCycle_GetAmbientRed(void);
double CTimeCycle_GetAmbientGreen(void);
double CTimeCycle_GetAmbientBlue(void);

#define RwEngineInstance (*rwengine)
extern RsGlobalType *RsGlobal;
extern IDirect3DDevice9 *&d3d9device;
extern RpLight *&pAmbient;
extern RpLight *&pDirect;
extern RpLight **pExtraDirectionals;
extern int &NumExtraDirLightsInWorld;
extern D3DLIGHT9 &gCarEnvMapLight;


extern int16 &CClock__ms_nGameClockSeconds;
extern uint8 &CClock__ms_nGameClockMinutes;
extern uint8 &CClock__ms_nGameClockHours;
extern int16 &CWeather__OldWeatherType;
extern int16 &CWeather__NewWeatherType;
extern float &CWeather__InterpolationValue;
extern float &CWeather__CloudCoverage;
extern float &CWeather__Foggyness;

// Layout pinned to the game's CColourSet (plugin-sdk CColourSet.h,
// gta-reversed ColourSet.h). NOTE: +0x18 is m_fAmbientBeforeBrightness*, NOT
// the timecyc "Dir" column: CTimeCycle::Initialise parses Dir but discards it
// (only the trailing directional multiplier is kept). The Dir colour is
// carried in Weather__Dir* (weather.cpp).
struct CColourSet {
	float ambientR, ambientG, ambientB;
	float ambientObjR, ambientObjG, ambientObjB;
	float ambientBeforeBrightnessR, ambientBeforeBrightnessG, ambientBeforeBrightnessB;
	short skyTopR, skyTopG, skyTopB;
	short skyBotR, skyBotG, skyBotB;
	short sunCoreR, sunCoreG, sunCoreB;
	short sunCoronaR, sunCoronaG, sunCoronaB;
	float sunSize, spriteSize, spriteBrightness;
	short shadowStrength, lightShadowStrength, poleShadowStrength;
	float farClip, fogStart, lightsOnGroundBrightness;
	short lowCloudsR, lowCloudsG, lowCloudsB;
	short fluffyBottomR, fluffyBottomG, fluffyBottomB;
	float waterR, waterG, waterB, waterA;
	float postFx1R, postFx1G, postFx1B, postFx1A;
	float postFx2R, postFx2G, postFx2B, postFx2A;
	float cloudAlpha;
	unsigned int highLightMinIntensity;
	unsigned short waterFogAlpha;
	float illumination;
	float lodDistMult;
};
static_assert(offsetof(CColourSet, ambientBeforeBrightnessR) == 0x18, "CColourSet layout");
static_assert(offsetof(CColourSet, skyTopR) == 0x24, "CColourSet layout");
static_assert(offsetof(CColourSet, farClip) == 0x50, "CColourSet layout");
static_assert(offsetof(CColourSet, cloudAlpha) == 0x98, "CColourSet layout");
static_assert(offsetof(CColourSet, highLightMinIntensity) == 0x9C, "CColourSet layout");
static_assert(offsetof(CColourSet, waterFogAlpha) == 0xA0, "CColourSet layout");
static_assert(offsetof(CColourSet, illumination) == 0xA4, "CColourSet layout");
static_assert(offsetof(CColourSet, lodDistMult) == 0xA8, "CColourSet layout");
static_assert(sizeof(CColourSet) == 0xAC, "CColourSet layout");
extern CColourSet &CTimeCycle__m_CurrentColours;

// Timecyc "Dir" column (sun light colour), 0-1 per channel. Written by
// weather.cpp; 0 until the first Weather_Update. NOT a CColourSet field - see
// the layout note above.
extern float Weather__DirRed, Weather__DirGreen, Weather__DirBlue;
void GetSunDirection(float &sx, float &sy, float &sz);

extern void **rwengine;
extern RwInt32 &CCustomCarEnvMapPipeline__ms_envMapPluginOffset;
extern RwInt32 &CCustomCarEnvMapPipeline__ms_envMapAtmPluginOffset;
extern RwInt32 &CCustomCarEnvMapPipeline__ms_specularMapPluginOffset;
#define GETENVMAP(m) RWPLUGINOFFSET(CustomEnvMapPipeMaterialData*, m, CCustomCarEnvMapPipeline__ms_envMapPluginOffset)
#define GETENVMAPATM(m) RWPLUGINOFFSET(CustomEnvMapPipeAtomicData*, m, CCustomCarEnvMapPipeline__ms_envMapAtmPluginOffset)
#define GETSPECMAP(m) RWPLUGINOFFSET(CustomSpecMapPipeMaterialData*, m, CCustomCarEnvMapPipeline__ms_specularMapPluginOffset)

extern RwReal &CCustomCarEnvMapPipeline__m_EnvMapLightingMult;
extern RwInt32 &CCustomBuildingDNPipeline__ms_extraVertColourPluginOffset;
extern RwReal &CCustomBuildingDNPipeline__m_fDNBalanceParam;

void CRenderer__RenderRoads(void);
void CRenderer__RenderEverythingBarRoads(void);
void CRenderer__RenderFadingInEntities(void);
void CRenderer__RenderFadingInUnderwaterEntities(void);
extern short &skyTopRed, &skyTopGreen, &skyTopBlue;
extern short &skyBotRed, &skyBotGreen, &skyBotBlue;

extern RwTexture *&gpWhiteTexture;


#define rpPDS_MAKEPIPEID(vendorID, pipeID)              \
    (((vendorID & 0xFFFF) << 16) | (pipeID & 0xFFFF))

enum RockstarPipelineIDs
{
	VEND_ROCKSTAR     = 0x0253F2,

	// PS2 pipes
	// building
	PDS_PS2_CustomBuilding_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x80),
	PDS_PS2_CustomBuilding_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x81),
	PDS_PS2_CustomBuildingDN_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x82),
	PDS_PS2_CustomBuildingDN_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x83),
	PDS_PS2_CustomBuildingEnvMap_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x8C),
	PDS_PS2_CustomBuildingEnvMap_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x8D),
	PDS_PS2_CustomBuildingDNEnvMap_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x8E),
	PDS_PS2_CustomBuildingDNEnvMap_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x8F),
	PDS_PS2_CustomBuildingUVA_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x90),
	PDS_PS2_CustomBuildingUVA_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x91),
	PDS_PS2_CustomBuildingDNUVA_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x92),
	PDS_PS2_CustomBuildingDNUVA_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x93),
	// car
	PDS_PS2_CustomCar_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x84),
	PDS_PS2_CustomCar_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x85),
	PDS_PS2_CustomCarEnvMap_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x86),
	PDS_PS2_CustomCarEnvMap_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x87),
//	PDS_PS2_CustomCarEnvMapUV2_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x8A),	// this does not exist
	PDS_PS2_CustomCarEnvMapUV2_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x8B),
	// skin
	PDS_PS2_CustomSkinPed_AtmPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x88),
	PDS_PS2_CustomSkinPed_MatPipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x89),

	// PC pipes
	RSPIPE_PC_CustomBuilding_PipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x9C),
	RSPIPE_PC_CustomBuildingDN_PipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x98),
	RSPIPE_PC_CustomCarEnvMap_PipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x9A),	// same as XBOX!

	// Xbox pipes
	RSPIPE_XBOX_CustomBuilding_PipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x9E),
	RSPIPE_XBOX_CustomBuildingDN_PipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x96),
	RSPIPE_XBOX_CustomBuildingEnvMap_PipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0xA0),
	RSPIPE_XBOX_CustomBuildingDNEnvMap_PipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0xA2),
	RSPIPE_XBOX_CustomCarEnvMap_PipeID = rpPDS_MAKEPIPEID(VEND_ROCKSTAR, 0x9A),	// same as PC!
};

uint32 GetPipelineID(RpAtomic *atomic);
void SetPipelineID(RpAtomic *atomic, uint32 id);

uint8 GetDefinedShader(RpAtomic* atomic);
void SetDefinedShader(RpAtomic* atomic, uint8 shader);
