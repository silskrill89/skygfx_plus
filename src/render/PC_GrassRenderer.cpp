//
//
//
//
//
// PC_GrassRenderer - interface class for drawing plants on GTA_PC/GTA_XBOX:
//
//	03/03/2003	-	Andrzej:	- started;
//	30/07/2004	-	JohnW:		- PC version of this stuff
//	10/04/2005	-	Andrzej:	- full port to GTA_PC/GTA_XBOX;
//
// --------------------------------------------------------------------------------------------------------
// Creating "one big" clump with many plant atomics:
// this doesn't seem to work. It seems that the code fills the buffer completely
// and then empties it by rendering out the contents. Fine on PS2, but on PC we want
// to cache TriPlants into clumps which we keep as long as possible. Otherwise the overhead of
// creating clumps is wasted
//
//


#include <rwcore.h>
#include <rpworld.h>

#include "skygfx.h"
#include "PC_GrassRenderer.h"

extern float &CTimer__ms_fTimeStep;
extern float &CWeather__Wind;
extern CVector& CWeather__WindDir;

#ifndef ASSERT
#define ASSERT(x)
#endif

#ifndef ASSERTMSG
#define ASSERTMSG(x, msg)
#endif

#ifndef FX_QUALITY_HIGH
#define FX_QUALITY_HIGH 2
#endif

static int g_fxQuality = FX_QUALITY_HIGH;

// Stub implementations for missing GTA SA functions
static uint32 g_randomSeed = 12345;

float CGeneral_GetRandomNumber(void) {
	g_randomSeed = g_randomSeed * 1103515245 + 12345;
	return (float)(g_randomSeed & 0x7FFFFFFF) / (float)0x7FFFFFFF;
}

float CGeneral_GetRandomNumberInRange(float min, float max) {
	return min + CGeneral_GetRandomNumber() * (max - min);
}

void CGeneral_SetRandomSeed(uint32 seed) {
	g_randomSeed = seed;
}

float CMaths_Sin(float x) { return sinf(x); }
int CMaths_Floor(float x) { return (int)floorf(x); }
int CMaths_Min(int a, int b) { return a < b ? a : b; }
int CMaths_Max(int a, int b) { return a > b ? a : b; }

CVector	CGrassRenderer::m_vecCameraPos;
float	CGrassRenderer::m_windBending	= 0.0f;
float	CGrassRenderer::m_closeDist	= 0.0f;
float	CGrassRenderer::m_farDist		= 10.0f;


// ------------------------------------------------------------------------
// VEG-I6 helpers: wind phase, terrain basis, player collision, 3-band LOD.
//
// Everything here is CPU-side and bounded:
//  - the terrain basis is built once per TriPlant (vertices are constant),
//  - the collision broad phase is one squared sphere test per TriPlant,
//  - LOD weights are evaluated in squared distance (no per-plant sqrt),
//  - the wind phase is a position hash (no extra RNG consumption, so the
//    global random sequence is unchanged).
// ------------------------------------------------------------------------

// 3-band LOD distances in metres (RAGE PlantsMgr.h:111-140, as collected in
// docs/reports/veg-V3-grass.md §1.3):
//   LOD0 fade 22-32 (cull 32), LOD1 15-25 near / 40-55 far, LOD2 30-45 near / 65-85 far.
#define GRASS_LOD0_FADE_IN		(22.0f)
#define GRASS_LOD0_FADE_OUT		(32.0f)
#define GRASS_LOD1_NEAR_IN		(15.0f)
#define GRASS_LOD1_NEAR_OUT		(25.0f)
#define GRASS_LOD1_FAR_IN		(40.0f)
#define GRASS_LOD1_FAR_OUT		(55.0f)
#define GRASS_LOD2_NEAR_IN		(30.0f)
#define GRASS_LOD2_NEAR_OUT		(45.0f)
#define GRASS_LOD2_FAR_IN		(65.0f)
#define GRASS_LOD2_FAR_OUT		(85.0f)

// the bands were authored for the default far distance (CPLANT_ALPHA_FAR_DIST)
#define GRASS_LOD_REF_DIST		(60.0f)

// wind phase: speed (radians/second) and amplitude of the per-plant sway
#define GRASS_WIND_PHASE_SPEED		(1.5f)
#define GRASS_WIND_PHASE_AMPLITUDE	(0.35f)

// largest frame delta integrated into the wind phase (seconds): a loading
// hitch must not jump the sway by a whole period
#define GRASS_WIND_MAX_DT			(0.25f)

// player collision proxy: sphere at the feet + vertical capsule body, metres
#define GRASS_COL_PUSH_RADIUS		(0.8f)
#define GRASS_COL_CAPSULE_HEIGHT		(1.8f)
#define GRASS_COL_PUSH_STRENGTH		(0.6f)
#define GRASS_COL_BROAD_RADIUS		(1.5f)

#define GRASS_TWO_PI				(6.2831853f)

// tangent basis of a plant triangle: right/up span the ground plane, at is
// the ground normal (the plant's height axis).
struct GrassBasis
{
	RwV3d	right;
	RwV3d	up;
	RwV3d	at;
};

static inline float GrassDistSqr(const CVector &a, const CVector &b)
{
	const float dx = a.x - b.x;
	const float dy = a.y - b.y;
	const float dz = a.z - b.z;
	return dx*dx + dy*dy + dz*dz;
}

// Cheap deterministic hash of a position into [0,1).  Used for the wind phase
// and the LOD dither; never touches the global random sequence.
static inline float GrassPosHash01(float x, float y, float z)
{
	float h = x*12.9898f + y*78.233f + z*37.719f;
	h = h - floorf(h);
	if(!(h >= 0.0f && h < 1.0f))
		h = 0.0f;	// NaN / inf guard
	return h;
}

// Ground-plane basis from the plant triangle's normal.  Degenerate triangles
// keep the identity basis; the normal is flipped up so plants never grow
// downwards whichever way the triangle is wound.
static inline void GrassBuildTerrainBasis(GrassBasis *pBasis, const CVector *v1, const CVector *v2, const CVector *v3)
{
	pBasis->right.x = 1.0f;	pBasis->right.y = 0.0f;	pBasis->right.z = 0.0f;
	pBasis->up.x    = 0.0f;	pBasis->up.y    = 1.0f;	pBasis->up.z    = 0.0f;
	pBasis->at.x    = 0.0f;	pBasis->at.y    = 0.0f;	pBasis->at.z    = 1.0f;
	if(!v1 || !v2 || !v3)
		return;

	const float e1x = v2->x - v1->x, e1y = v2->y - v1->y, e1z = v2->z - v1->z;
	const float e2x = v3->x - v1->x, e2y = v3->y - v1->y, e2z = v3->z - v1->z;

	float nx = e1y*e2z - e1z*e2y;
	float ny = e1z*e2x - e1x*e2z;
	float nz = e1x*e2y - e1y*e2x;

	const float nLen2 = nx*nx + ny*ny + nz*nz;
	if(!(nLen2 > 1e-12f))
		return;		// degenerate triangle - keep upright

	const float invN = 1.0f / sqrtf(nLen2);
	nx *= invN; ny *= invN; nz *= invN;
	if(nz < 0.0f)
	{
		nx = -nx; ny = -ny; nz = -nz;
	}

	// tangent in the ground plane: cross(worldZ, n), or cross(worldY, n)
	// when n is (nearly) vertical.
	float tx, ty, tz;
	if(nz > -0.99f && nz < 0.99f)
	{
		tx = -ny;	ty = nx;	tz = 0.0f;
	}
	else
	{
		tx = nz;	ty = 0.0f;	tz = -nx;
	}
	const float tLen2 = tx*tx + ty*ty + tz*tz;
	if(!(tLen2 > 1e-12f))
		return;
	const float invT = 1.0f / sqrtf(tLen2);
	tx *= invT; ty *= invT; tz *= invT;

	pBasis->right.x = tx;			pBasis->right.y = ty;			pBasis->right.z = tz;
	pBasis->at.x    = nx;			pBasis->at.y    = ny;			pBasis->at.z    = nz;
	// up = cross(n, t)
	pBasis->up.x    = ny*tz - nz*ty;
	pBasis->up.y    = nz*tx - nx*tz;
	pBasis->up.z    = nx*ty - ny*tx;
}

// Trapezoid weight from squared distance: 0 at in0, 1 between in1 and out0,
// 0 at out1.  Linear in d^2 (no sqrt per plant); divisions are guarded.
static inline float GrassBandWeightSqr(float d2, float in0, float in1, float out0, float out1)
{
	const float i0 = in0*in0, i1 = in1*in1, o0 = out0*out0, o1 = out1*out1;
	if(d2 <= i0 || d2 >= o1)
		return 0.0f;
	if(d2 < i1)
	{
		const float den = i1 - i0;
		return (den > 1e-7f) ? ((d2 - i0) / den) : 1.0f;
	}
	if(d2 <= o0)
		return 1.0f;
	const float den = o1 - o0;
	return (den > 1e-7f) ? ((o1 - d2) / den) : 0.0f;
}

// Crossfaded 3-band LOD weight: max of the three bands, so overlapping bands
// dissolve into each other.  LOD0 owns the near field (no rising edge).
static inline float GrassLodWeightSqr(float d2)
{
	float w = 0.0f;
	{
		const float e0 = GRASS_LOD0_FADE_IN*GRASS_LOD0_FADE_IN;
		const float e1 = GRASS_LOD0_FADE_OUT*GRASS_LOD0_FADE_OUT;
		if(d2 <= e0)
			w = 1.0f;
		else if(d2 < e1)
			w = (e1 - d2) / (e1 - e0);
	}

	const float w1 = GrassBandWeightSqr(d2, GRASS_LOD1_NEAR_IN, GRASS_LOD1_NEAR_OUT, GRASS_LOD1_FAR_IN, GRASS_LOD1_FAR_OUT);
	const float w2 = GrassBandWeightSqr(d2, GRASS_LOD2_NEAR_IN, GRASS_LOD2_NEAR_OUT, GRASS_LOD2_FAR_IN, GRASS_LOD2_FAR_OUT);
	if(w1 > w) w = w1;
	if(w2 > w) w = w2;
	return w;
}



static
CPPTriPlantBuffer	PPTriPlantBuffer;




//
//
//
//
CGrassRenderer::CGrassRenderer()
{
}


//
//
//
//
CGrassRenderer::~CGrassRenderer()
{
}




//
//
//
//
void CGrassRenderer::Shutdown()
{
	// do nothing
}


//static uint16		m_oldScanCode = -1;
static uint16 		m_currScanCode = -1;
//static RpAtomic**	m_uploadedPlantModelsSet = NULL;

//
//
//
//
void CGrassRenderer::SetCurrentScanCode(uint16 currScanCode)
{
	m_currScanCode = currScanCode;
}



//
//
//
//
void CGrassRenderer::AddTriPlant(PPTriPlant *pSrcPlant, uint32 ePlantModelSet)
{
	if(!pSrcPlant)
		return;

	PPTriPlantBuffer.ChangeCurrentPlantModelsSet(ePlantModelSet);

	PPTriPlant *pDstPlant = PPTriPlantBuffer.GetPPTriPlantPtr(1);

	*pDstPlant = *pSrcPlant;
	
	PPTriPlantBuffer.IncreaseBufferIndex(ePlantModelSet, 1);

}// end of CGrassRenderer::AddPlantCluster()...



//
//
//
//
void CGrassRenderer::FlushTriPlantBuffer()
{
	PPTriPlantBuffer.Flush();
}



//
//
//
//
bool8 CGrassRenderer::SetPlantModelsTab(uint32 index, RpAtomic** plantModels)
{
	return(PPTriPlantBuffer.SetPlantModelsTab(index, plantModels));
}


//
//
//
//
RpAtomic** CGrassRenderer::GetPlantModelsTab(uint32 index)
{
	return(PPTriPlantBuffer.GetPlantModelsTab(index));
}



//
//
//
// updates global camera pos; should be called every frame;
//
void CGrassRenderer::SetGlobalCameraPos(const CVector& camPos)
{
	m_vecCameraPos = camPos;
}


//
//
//
// sets FAR_ALPHA_DIST and CLOSE_ALPHA_DIST, which control how alpha fading works:
//
void CGrassRenderer::SetCloseFarAlphaDist(float closeDist, float farDist)
{
	m_closeDist	= closeDist;
	m_farDist	= farDist;
}



//
//
//
//
void CGrassRenderer::SetGlobalWindBending(float bending)
{
	m_windBending = bending;
}







static RwTexture *_pPlantTexture=NULL;

//
//
//
//
static
RpMaterial* setMatColourAndTextureCB(RpMaterial* pMat, void* pData)
{

RwRGBA* pCol = (RwRGBA*)pData;

	RpMaterialSetColor(pMat, pCol);

	// A NULL _pPlantTexture means the TriPlant had no resolved texture
	// (missing / out-of-range PlantSurfProp texture id). Keep the material's
	// existing loaded texture instead of clearing it: calling
	// RpMaterialSetTexture(pMat, NULL) turns the draw untextured.
	RwTexture *pOldTexture = RpMaterialGetTexture(pMat);
	if(_pPlantTexture && pOldTexture != _pPlantTexture)
	{
		RpMaterialSetTexture(pMat, _pPlantTexture);
	}

	return(pMat);
}

//
//
//
//
static
void SetMaterialColourAndTexture(RpAtomic* pAtomic, RwRGBA color, RwTexture *pTexture)
{
	if(!pAtomic)
		return;

	RpGeometry* pGeom = RpAtomicGetGeometry(pAtomic);
	if(!pGeom)
		return;

	_pPlantTexture = pTexture;

	RpGeometryForAllMaterials(pGeom, setMatColourAndTextureCB, &color);
}


// ------------------------------------------------------------------------
// [Plants] bounded draw receipt (cap 32 lines per process).
//
// Emitted from the actual draw site in DrawTriPlants() for each distinct
// (mode, texture, colour) state that reaches RpAtomicRender():
//   mode      - plant model set being flushed (CPPTriPlantBuffer, 0..3);
//   tex       - texture handed to SetMaterialColourAndTexture() (NULL means
//               the material keeps its previously loaded texture);
//   col       - material RGBA actually uploaded (R | G<<8 | B<<16 | A<<24);
//   alphaTest - (alphaTestFunction << 8) | (alphaTestRef & 0xFF), read back
//               from the RW render-state cache just before the draw;
//   blend     - ((srcBlend & 0xFF) << 8) | (dstBlend & 0xFF), same source.
// POD, render thread only, never reused.
// ------------------------------------------------------------------------
#define PLANTS_RECEIPT_CAP				(32)
static int		s_plantsReceiptCount	= 0;
static int		s_plantsReceiptLastMode	= -1;
static void		*s_plantsReceiptLastTex	= NULL;
static unsigned	s_plantsReceiptLastCol	= 0;
static int		s_drawPlantModelsSet	= -1;	// set by CPPTriPlantBuffer::Flush

static void grassPlantsReceipt(int mode, RwTexture *tex, const RwRGBA &col)
{
	if(s_plantsReceiptCount >= PLANTS_RECEIPT_CAP)
		return;

	const unsigned col32 = (unsigned)col.red
	                     | ((unsigned)col.green << 8)
	                     | ((unsigned)col.blue << 16)
	                     | ((unsigned)col.alpha << 24);
	if(mode == s_plantsReceiptLastMode
			&& (void*)tex == s_plantsReceiptLastTex
			&& col32 == s_plantsReceiptLastCol)
		return;
	s_plantsReceiptLastMode	= mode;
	s_plantsReceiptLastTex	= (void*)tex;
	s_plantsReceiptLastCol	= col32;
	s_plantsReceiptCount++;

	// Pre-seeded: a failed RwRenderStateGet leaves the out-param untouched.
	RwUInt32 alphaFn = rwALPHATESTFUNCTIONALWAYS, alphaRef = 0;
	RwUInt32 srcBlend = rwBLENDSRCALPHA, dstBlend = rwBLENDINVSRCALPHA;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphaFn);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alphaRef);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &srcBlend);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &dstBlend);
	const int alphaTest = ((int)alphaFn << 8) | (int)(alphaRef & 0xFF);
	const int blend = ((int)(srcBlend & 0xFF) << 8) | (int)(dstBlend & 0xFF);

	dbglog("[Plants] mode=%d tex=%p col=%08x alphaTest=%d blend=%d",
	       mode, (void*)tex, col32, alphaTest, blend);
}


//
//
//
//
//
// DrawTriPlants: renders buffered TriPlants.
// The plant frame matrix is written directly (no RwFrameTranslate /
// RwFrameUpdateObjects per plant) and restored once per TriPlant: the next
// plant's identity-basis write rewrites every field it reads, so the
// intermediate restores were redundant.  Material uploads are
// change-detected, and the near-fade cull compares squared distances.
//
RwBool CGrassRenderer::DrawTriPlants(PPTriPlant *triPlants, RwInt32 numTriPlants, RpAtomic** plantModelsTab, RwMatrix *pLTM)
{
		ASSERT(triPlants);
		ASSERT(plantModelsTab);

		if(!triPlants || !plantModelsTab)
			return(FALSE);


int32 TriIdx = 0;

		// last material state pushed - used to skip
		// SetMaterialColourAndTexture() when nothing changed:
		RpAtomic	*pLastAtomic	= NULL;
		RwTexture	*pLastTexture	= NULL;
		RwRGBA		lastColour		= { 0, 0, 0, 0 };

		// ---- VEG-I6 per-frame wind phase ----
		// CTimer::ms_fTimeStep is in milliseconds (see motion_fx.cpp's wind
		// clock and postfx_temporal.cpp's * 0.001f), so convert to seconds
		// before integrating - adding it raw advanced ~50 rad per frame.
		// sin() is 2*pi periodic, so wrapping the accumulator at 2*pi is
		// continuous; resetting it to 0 lost the fractional phase and froze
		// the per-plant wave.
		static float s_windPhase = 0.0f;
		{
			float windDt = CTimer__ms_fTimeStep * 0.001f;	// ms -> s
			if(!(windDt >= 0.0f))	// also catches NaN; paused reads 0
				windDt = 0.0f;
			if(windDt > GRASS_WIND_MAX_DT)
				windDt = GRASS_WIND_MAX_DT;	// clamp a long hitch
			s_windPhase += windDt * GRASS_WIND_PHASE_SPEED;
			if(!(s_windPhase >= 0.0f && s_windPhase < GRASS_TWO_PI))
			{
				s_windPhase = fmodf(s_windPhase, GRASS_TWO_PI);	// keep the fraction
				if(!(s_windPhase >= 0.0f && s_windPhase < GRASS_TWO_PI))
					s_windPhase = 0.0f;	// NaN / inf guard
			}
		}

		// ---- VEG-I6 LOD band scale ----
		// The documented band distances were authored for the default 60 m plant
		// distance; keep them relative to the configured far distance and apply the
		// same medium-quality reduction the single band used to have.
		float bandScale = ((CGrassRenderer::m_farDist > 1.0f) ? CGrassRenderer::m_farDist : GRASS_LOD_REF_DIST) / GRASS_LOD_REF_DIST;
		if(g_fxQuality < FX_QUALITY_HIGH)
			bandScale *= 0.5f;
		if(!(bandScale > 1e-4f))
			bandScale = 1.0f;
		const float invBandScale2 = 1.0f / (bandScale*bandScale);
		const float cullDist = GRASS_LOD2_FAR_OUT * bandScale;
		const float cullDist2 = cullDist * cullDist;

		// ---- VEG-I6 player collision proxy ----
		// Only the player is reachable from this TU (FindPlayerPed, gta.h); vehicles
		// have no declaration here, so the capsule is the player's vertical body.
		CPlaceable *pPlayer = FindPlayerPed(-1);
		CVector playerPos(0.0f, 0.0f, 0.0f);
		const bool8 hasPlayer = (pPlayer != NULL);
		if(hasPlayer)
			playerPos = pPlayer->GetPosition();

		//do for all the TriPlants in the buffer
		while(numTriPlants > TriIdx)
		{	
			PPTriPlant *pCurrTriPlant = &triPlants[TriIdx];

			const CVector *v1 = (CVector*)&(pCurrTriPlant->V1);
			const CVector *v2 = (CVector*)&(pCurrTriPlant->V2);
			const CVector *v3 = (CVector*)&(pCurrTriPlant->V3);

			// ----- VEG-I6 terrain basis (once per TriPlant) -----
			GrassBasis basis;
			GrassBuildTerrainBasis(&basis, v1, v2, v3);

			// ----- far cull on the whole triangle -----
			// Max squared distance over the centre and the 3 vertices: only cull
			// when every point is past the last LOD band.
			float maxDist2 = GrassDistSqr(pCurrTriPlant->center, m_vecCameraPos);
			{
				float d2 = GrassDistSqr(*v1, m_vecCameraPos); if(d2 > maxDist2) maxDist2 = d2;
				d2 = GrassDistSqr(*v2, m_vecCameraPos); if(d2 > maxDist2) maxDist2 = d2;
				d2 = GrassDistSqr(*v3, m_vecCameraPos); if(d2 > maxDist2) maxDist2 = d2;
			}
			if(maxDist2 > cullDist2)
			{
				TriIdx++;
				continue; //too far away to render
			}

			// ----- VEG-I6 collision broad phase: one sphere test per TriPlant -----
			bool8 collideTri = FALSE;
			if(hasPlayer)
			{
				float triRadius2 = GrassDistSqr(*v1, pCurrTriPlant->center);
				{
					float d2 = GrassDistSqr(*v2, pCurrTriPlant->center); if(d2 > triRadius2) triRadius2 = d2;
					d2 = GrassDistSqr(*v3, pCurrTriPlant->center); if(d2 > triRadius2) triRadius2 = d2;
				}
				const float broad = sqrtf(triRadius2) + GRASS_COL_BROAD_RADIUS;
				collideTri = (GrassDistSqr(pCurrTriPlant->center, playerPos) < broad*broad);
			}


			RpAtomic* pAtomic	= NULL;
			if(pCurrTriPlant->model_id < PPTRIPLANT_MODELS_TAB_SIZE)
				pAtomic = plantModelsTab[pCurrTriPlant->model_id];	//select the model
			ASSERT(pAtomic);
			if(!pAtomic)
			{
				TriIdx++;
				continue;	// invalid model id or missing model - skip
			}
			RwFrame *pFrame		= RpAtomicGetFrame(pAtomic);
			ASSERT(pFrame);
			if(!pFrame)
			{
				TriIdx++;
				continue;
			}
			RwMatrix *pRwMatrix	= RwFrameGetMatrix(pFrame);
			ASSERT(pRwMatrix);
			if(!pRwMatrix)
			{
				TriIdx++;
				continue;
			}

			// Save original matrix once per TriPlant; it is restored after all
			// plants of this TriPlant have been drawn.
			RwMatrix origMatrix = *pRwMatrix;

			// want same values for plant positions each time...
			// m_Seed[] is a float in [0,1): scale it into the 32-bit seed space
			// first.  Casting the raw float truncates every TriPlant to seed 0,
			// so every triangle replays the same LCG sequence (and the same
			// placement pattern).  The double product stays < 2^32, so the
			// cast is in range; NaN / negative / huge values fall back to 0.
			const float seedValue = pCurrTriPlant->seed;
			uint32 seed32 = 0;
			if(seedValue > 0.0f && seedValue < 1.0f)
				seed32 = (uint32)((double)seedValue * 4294967296.0);	// [0,1) -> [0,2^32)
			else if(seedValue >= 1.0f && seedValue < 4294967296.0f)
				seed32 = (uint32)seedValue;	// already a raw 32-bit seed
			CGeneral_SetRandomSeed(seed32);

			RwRGBA PCcolour;
			const uint8 srcAlpha = pCurrTriPlant->color.alpha;
			// Far-distance thinning is done per plant by the 3-band LOD crossfade
			// below (finer than one alpha per TriPlant), so the material keeps the
			// authored alpha.
			PCcolour.alpha = srcAlpha;

			// intensity support:  final_I = I + VarI*rand01()
			// Applied per plant (W8-1) inside the plant loop below, so the
			// material is uploaded there instead of once per TriPlant.
			const int baseIntensity = CMaths_Min((int)pCurrTriPlant->intensity, 255);
			const int intensityVar = (int)pCurrTriPlant->intensity_var;
			const RwRGBA baseColour = pCurrTriPlant->color;
			

			/* I would prefer to have cached clumps containing the atomics for
				each TriPlant and render those instead. But currently the buffer is 
				constantly filled then emptied so a good bit of code needs re-written.
				Come back to this later to optimise? - JW */
				

			// render a single triPlant full of the desired model
			const int32 count = pCurrTriPlant->num_plants; 
			bool8 receiptLogged = FALSE;	// one [Plants] line per TriPlant draw
			for(int32 i=0; i<count; i++)
			{
				const float s = CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
				const float t = CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
				CVector posPlant;
				CGrassRenderer::GenPointInTriangle(&posPlant, v1, v2, v3, s, t);

				// check if point too close to camera to render safely
				CVector diff(posPlant - m_vecCameraPos);
				const float plantDist2 = diff.x*diff.x + diff.y*diff.y + diff.z*diff.z;

#define	NEAR_FADE_OUT	(2)

				const float nearFadeLimit = CGrassRenderer::m_closeDist - NEAR_FADE_OUT;

				// Compare squared distances (no sqrt per plant). For a
				// non-positive limit keep the original ordered test, since
				// squaring would flip the comparison.
				bool8 tooClose;
				if(nearFadeLimit > 0.0f)
				{
					tooClose = (plantDist2 < nearFadeLimit*nearFadeLimit);
				}
				else
				{
					tooClose = (diff.Magnitude() < nearFadeLimit);
				}

				if(tooClose)
				{
					// call getting random number to avoid problems with generating XYZ scale, bending and intensity variation:
					CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
					CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
					CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
					CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
					continue; //too close to render
				}


				// Far-faded out (alpha 0): consume the same random numbers the
				// rendering path below would (XY scale, Z scale, wind bend,
				// intensity) so the global sequence stays identical, then skip
				// the matrix work and the draw.
				if(PCcolour.alpha == 0)
				{
					CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
					CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
					CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
					CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
					continue;
				}

				// ---- VEG-I6 3-band LOD crossfade (stochastic, squared distance) ----
				// Keep a plant with probability = its band weight so overlapping
				// bands dissolve into each other instead of popping.  The dither
				// is a position hash, decorrelated from the s/t placement randoms.
				{
					const float band = GrassLodWeightSqr(plantDist2 * invBandScale2);
					if(band < 1.0f)
					{
						const float dither = GrassPosHash01(posPlant.x*1.7f, posPlant.y*2.3f, posPlant.z*3.1f);
						if(band <= 0.0f || dither >= band)
						{
							// consume the same randoms as the render path below
							CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
							CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
							CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
							CGeneral_GetRandomNumberInRange(0.0f, 1.0f);
							continue;
						}
					}
				}

				// ---- VEG-I6 player capsule push ----
				// Sphere at the feet + vertical capsule body, only for TriPlants
				// that passed the broad phase.  No RNG is consumed.
				if(collideTri)
				{
					float closestZ = posPlant.z;
					if(closestZ < playerPos.z)
						closestZ = playerPos.z;
					else if(closestZ > playerPos.z + GRASS_COL_CAPSULE_HEIGHT)
						closestZ = playerPos.z + GRASS_COL_CAPSULE_HEIGHT;

					const float pdx = posPlant.x - playerPos.x;
					const float pdy = posPlant.y - playerPos.y;
					const float pdz = posPlant.z - closestZ;
					const float pd2 = pdx*pdx + pdy*pdy + pdz*pdz;
					const float pushR = GRASS_COL_PUSH_RADIUS;
					if(pd2 < pushR*pushR)
					{
						const float pd = sqrtf(pd2);
						if(pd > 1e-4f)
						{
							const float push = ((1.0f - pd/pushR) * GRASS_COL_PUSH_STRENGTH) / pd;
							posPlant.x += pdx*push;
							posPlant.y += pdy*push;
							posPlant.z += pdz*push;
						}
						else
						{
							// plant exactly on the capsule axis - deterministic push
							posPlant.x += GRASS_COL_PUSH_STRENGTH;
						}
					}
				}

				// Position the plant by writing the modelling matrix directly:
				// RwFrameTranslate() additionally syncs every object attached
				// to the frame (RwFrameUpdateObjects), which is pointless here.
				// The basis is rewritten every plant because the 64-byte
				// restore is deferred to the end of the TriPlant.
				// ---- VEG-I6 terrain-oriented basis + scaling ----
				// final_SclXY = SclXY + SclVarXY*rand01()
				const float	variationXY	= pCurrTriPlant->scale_var_xy;
				const float	scaleXY		= pCurrTriPlant->scale.x + variationXY*CGeneral_GetRandomNumberInRange(0.0f, 1.0f);	

				// calculate a z scaling value and apply to matrix
				const float	variationZ	= pCurrTriPlant->scale_var_z;
				const float	scaleZ		= pCurrTriPlant->scale.y + variationZ*CGeneral_GetRandomNumberInRange(0.0f, 1.0f);

				pRwMatrix->right.x = basis.right.x * scaleXY;	// scale in XY
				pRwMatrix->right.y = basis.right.y * scaleXY;
				pRwMatrix->right.z = basis.right.z * scaleXY;
				pRwMatrix->up.x    = basis.up.x * scaleXY;
				pRwMatrix->up.y    = basis.up.y * scaleXY;
				pRwMatrix->up.z    = basis.up.z * scaleXY;
				pRwMatrix->at.x    = basis.at.x * scaleZ;		// scale in Z
				pRwMatrix->at.y    = basis.at.y * scaleZ;
				pRwMatrix->at.z    = basis.at.z * scaleZ;
				pRwMatrix->pos     = *(RwV3d*)&posPlant;
				rwMatrixSetFlags(pRwMatrix, rwMATRIXTYPENORMAL);
				// ----- end of scaling stuff ------


				// ---- muck about with the matrix to make atomic look blown by the wind --------
				// use here wind_bend_scale & wind_bend_var
				//	final_bend = [ 1.0 + (bend_var*rand(-1,1)) ] * [ global_wind * bend_scale ]
				const float variationBend = pCurrTriPlant->wind_bend_var;
				float bending =	(1.0f + (variationBend*CGeneral_GetRandomNumberInRange(0.0f, 1.0f))) *
								(m_windBending * pCurrTriPlant->wind_bend_scale);

				// per-plant phase from a position hash (CE _DetailBending object
				// phase / RAGE per-instance seed); no RNG consumption.
				const float windWave = CMaths_Sin(GrassPosHash01(posPlant.x, posPlant.y, posPlant.z) * GRASS_TWO_PI + s_windPhase);
				bending *= (1.0f + GRASS_WIND_PHASE_AMPLITUDE * windWave);

				// shear the Z row along the tangent basis
				pRwMatrix->at.x += (basis.right.x + basis.up.x) * bending;
				pRwMatrix->at.y += (basis.right.y + basis.up.y) * bending;
				pRwMatrix->at.z += (basis.right.z + basis.up.z) * bending;

				// Renormalise the sheared row to its pre-shear length (the Z scale):
				// CE's _MainBending does normalize(vNewPos)*fLength; without this the
				// plant stretches by sqrt(1 + bend^2).
				{
					const float atLen2 = pRwMatrix->at.x*pRwMatrix->at.x + pRwMatrix->at.y*pRwMatrix->at.y + pRwMatrix->at.z*pRwMatrix->at.z;
					if(atLen2 > 1e-7f && scaleZ > 1e-7f)
					{
						const float atScale = scaleZ / sqrtf(atLen2);
						pRwMatrix->at.x *= atScale;
						pRwMatrix->at.y *= atScale;
						pRwMatrix->at.z *= atScale;
					}
				}
				// ----- end of wind stuff -----

				// ---- per-plant intensity variance (W8-1, centered) ----
				// final_I = clamp(I + VarI*(rand01()-0.5), 0, 255). Centered around
				// the authored base intensity so average brightness is preserved.
				// The old additive-only form (I + VarI*rand01()) biased +var/2
				// brighter, which pushed already-saturated greens toward lime/yellow
				// and read as salt-and-pepper speckle. One RNG draw per plant is
				// preserved (skip paths above consume the same draw).
				const float intensityJitter = CGeneral_GetRandomNumberInRange(0.0f, 1.0f) - 0.5f;
				int variedIntensity = baseIntensity + (int)((float)intensityVar * intensityJitter);
				if(variedIntensity < 0) variedIntensity = 0;
				if(variedIntensity > 255) variedIntensity = 255;
#define CALC_COLOR_INTENSITY(COLOR, I)			uint8((uint16(COLOR)*uint16(I)) >> 8)
				PCcolour.red	= CALC_COLOR_INTENSITY(baseColour.red,		variedIntensity);
				PCcolour.green	= CALC_COLOR_INTENSITY(baseColour.green,	variedIntensity);
				PCcolour.blue	= CALC_COLOR_INTENSITY(baseColour.blue,		variedIntensity);
#undef CALC_COLOR_INTENSITY

				// The intensity now varies per plant, so the material can no
				// longer be set once per TriPlant.  Only touch it when the
				// atomic, texture or computed RGBA actually changed since the
				// last upload.
				if((pAtomic != pLastAtomic)
						|| (pCurrTriPlant->texture_ptr != pLastTexture)
						|| (lastColour.red != PCcolour.red)
						|| (lastColour.green != PCcolour.green)
						|| (lastColour.blue != PCcolour.blue)
						|| (lastColour.alpha != PCcolour.alpha))
				{
					SetMaterialColourAndTexture(pAtomic, PCcolour, pCurrTriPlant->texture_ptr);
					pLastAtomic = pAtomic;
					pLastTexture = pCurrTriPlant->texture_ptr;
					lastColour = PCcolour;
				}

				// [Plants] bounded receipt: log the first plant actually drawn
				// for this TriPlant (after the skip paths and material upload).
				if(!receiptLogged)
				{
					grassPlantsReceipt(s_drawPlantModelsSet, pCurrTriPlant->texture_ptr, PCcolour);
					receiptLogged = TRUE;
				}

				RwMatrixUpdate(pRwMatrix);

				// Push modelling -> LTM for this plant.  The D3D9 atomic
				// instance node reads the frame LTM (RwFrameGetLTM returns
				// &frame->ltm), not the modelling matrix written above.
				// RwFrameUpdateObjects only marks the frame dirty; the next
				// RwFrameGetLTM copies modelling -> ltm and clears the flag
				// (0x7F0910 / 0x8097D0 in the SA exe), so one call per
				// TriPlant would leave every plant but the first drawing with
				// the first plant's LTM - the call has to stay per plant,
				// exactly what the old per-plant RwFrameTranslate did.
				RwFrameUpdateObjects(pFrame);

				// do the rendering stuff
				RpAtomicRender(pAtomic);

			}//for(int32 i=0; i<count; i++)...

			// One 64-byte restore per TriPlant instead of one per plant:
			// the identity-basis write at the start of each plant rewrites
			// every field the next plant reads, so intermediate restores
			// are redundant.
			*pRwMatrix = origMatrix;

			// Restoring modelling alone would leave the LTM on the last
			// plant; one update per TriPlant re-derives it from the restored
			// matrix (the per-plant updates above are already consumed).
			RwFrameUpdateObjects(pFrame);
			
			TriIdx++;
		}// end of while(numTriPlants > TriIdx)...

        return(TRUE);
}// end of CPPTriPlantBuffer::DrawTriPlants()...




//
//
//
//
#ifdef __GNUC__
#pragma mark --- PPTriPlantBuffer stuff ---
#endif

//
//
//
//
CPPTriPlantBuffer::CPPTriPlantBuffer()
{
	this->m_currentIndex = 0;
	this->SetPlantModelsSet(PPPLANTBUF_MODEL_SET0);
	
	for(int32 i=0; i<PPTRIPLANT_MODELS_TAB_SIZE; i++)
	{
		m_pPlantModelsTab[i] = NULL;
	}
}

//
//
//
//
CPPTriPlantBuffer::~CPPTriPlantBuffer()
{

}


//
//
//
//
void CPPTriPlantBuffer::Flush()
{
	if(m_currentIndex>0)
	{
		RpAtomic** plantModels = NULL;
	
		// flush the buffer:
		switch(this->m_plantModelsSet)
		{
			case(PPPLANTBUF_MODEL_SET0):	plantModels = m_pPlantModelsTab[0];		break;
			case(PPPLANTBUF_MODEL_SET1):	plantModels = m_pPlantModelsTab[1];		break;
			case(PPPLANTBUF_MODEL_SET2):	plantModels = m_pPlantModelsTab[2];		break;
			case(PPPLANTBUF_MODEL_SET3):	plantModels = m_pPlantModelsTab[3];		break;
			default:						plantModels = NULL;						break;
		}
		ASSERTMSG(plantModels, "Unknown PlantModelsSet!");
		if(!plantModels)
		{
			// no models for this set - drop the buffered plants instead of
			// dereferencing a NULL models table in DrawTriPlants():
			m_currentIndex = 0;
			return;
		}


#if 0
		// this is not necessary for PC/Xbox:

		//
		// decide if we need to upload PlantModelsSet (maybe it's already uploaded):
		//
		bool8 bUploadPlantModels = FALSE;

		// detect "next frame" change:
		if(m_oldScanCode != m_currScanCode)
		{
			m_oldScanCode		= m_currScanCode;
			bUploadPlantModels	= TRUE;
		}

		// detect "next model set" change during frame:
		if(plantModels != m_uploadedPlantModelsSet)
		{
			bUploadPlantModels			= TRUE;
			m_uploadedPlantModelsSet	= plantModels;
		}

		//bUploadPlantModels = TRUE;
#endif

		// save current seed:
		const uint32 nextSeed = CGeneral_GetRandomNumber();
		{
			s_drawPlantModelsSet = this->m_plantModelsSet;
			CGrassRenderer::DrawTriPlants(m_Buffer, m_currentIndex, plantModels,	NULL);
			s_drawPlantModelsSet = -1;
			m_currentIndex = 0;
		}
		// restore randomness:
		CGeneral_SetRandomSeed(nextSeed);
	}
}


//
//
//
//
PPTriPlant* CPPTriPlantBuffer::GetPPTriPlantPtr(int32 amountToAdd)
{
	if(amountToAdd < 1)
		amountToAdd = 1;

	if((this->m_currentIndex+amountToAdd) > PPTRIPLANT_BUFFER_SIZE)
	{
		this->Flush();
	}

	// Flush() resets the index; clamp defensively so the returned
	// pointer can never point outside m_Buffer[]:
	if(this->m_currentIndex < 0 || this->m_currentIndex >= PPTRIPLANT_BUFFER_SIZE)
		this->m_currentIndex = 0;

	return(&this->m_Buffer[m_currentIndex]);

}


//
//
//
//

void CPPTriPlantBuffer::ChangeCurrentPlantModelsSet(int32 newSet)
{
	// different modes of pipeline?
	if(this->GetPlantModelsSet() != newSet)
	{
		// flush contents of old pipeline mode:
		this->Flush();
		
		// set new pipeline mode:
		this->SetPlantModelsSet(newSet);
	}

}


//
//
//
//
void CPPTriPlantBuffer::IncreaseBufferIndex(int32 pipeMode, int32 amount)
{
	if(this->GetPlantModelsSet() != pipeMode)
	{
		// incompatible pipeline modes!
		ASSERTMSG(FALSE, "Incompatible pipeline modes!");
		return;
	}

	if(amount <= 0)
		return;		// never let the index go backwards

	this->m_currentIndex += amount;
	if(this->m_currentIndex >= PPTRIPLANT_BUFFER_SIZE)
	{
		this->Flush();
	}
}



//
//
//
//
bool8 CPPTriPlantBuffer::SetPlantModelsTab(uint32 index, RpAtomic** pPlantModels)
{
	if(index >= PPTRIPLANT_MODELS_TAB_SIZE)
		return(FALSE);
		
	this->m_pPlantModelsTab[index] = pPlantModels;

	return(TRUE);
}



//
//
//
//
RpAtomic** CPPTriPlantBuffer::GetPlantModelsTab(uint32 index)
{
	if(index >= PPTRIPLANT_MODELS_TAB_SIZE)
		return(NULL);
		
	RpAtomic** plantModels = this->m_pPlantModelsTab[index];

	return(plantModels);
}





