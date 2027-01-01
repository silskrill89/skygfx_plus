// pipeline_lights.cpp - material/zero/light colour+direction constant
// uploads (rw cache -> VS/PS registers), force and local-space variants.
// Split from pipelinecommon.cpp (pure move); declarations in skygfx.h.
#include "pipeline_lights.h"
#include "diagnostics.h"

// --- sanity receipt -----------------------------------------------------
// [PipeLights] once per second: dir0/col0 are the latest slot-0 (pDirect)
// direction/colour uploaded (direct light is always the first colour and the
// first direction uploaded after each emit on every pipe path); n and the
// flags cover the window since the previous emit.
//   n       : real light uploads in the window (colour + direction calls for
//             a present, enabled light). The explicit zero-fill uploads are
//             NOT counted, so n=0 means no direct/extra light was uploaded
//             (stale/black c5-c18 on buildings).
//   anyNaN  : any uploaded light component was non-finite before sanitizing
//   anyZero : any uploaded light colour or direction was exactly (0,0,0)
//   pin     : [DirPin] mode at emit (main_lights.cpp Lights_DirPinMode):
//             0 = no pin (legacyFaithful / none yet), 1 = cutscene canonical
//             pin, 2 = gameplay pDirect colour pin. Appended field; all
//             earlier fields keep their order and meaning (key=value parsers
//             read by name, e.g. tools/intro_flash_check.py).
// 1 s window (not DBGLOG_THROTTLE_MS = 2 s): bounded to one line per second.
enum { PIPE_LIGHT_WINDOW_MS = 1000 };

// [DirPin] mode (main_lights.cpp, non-static): 0/1/2 as documented above.
extern int Lights_DirPinMode(void);

static DWORD s_plStamp = 0;          // tick of last emit (0 = never)
static int   s_plWndN = 0;           // light uploads in the current window
static int   s_plWndNaN = 0;
static int   s_plWndZero = 0;
static bool  s_plWndHaveCol = false, s_plWndHaveDir = false;
static float s_plLastCol[3] = { 0.0f, 0.0f, 0.0f };
static float s_plLastDir[3] = { 0.0f, 0.0f, 0.0f };
static int   s_plFixedTotal = 0;

static void
pipeLightsReceiptTick(void)
{
	DWORD now = GetTickCount();
	if(s_plStamp == 0 && s_plWndN == 0)
		return; // nothing uploaded yet
	if(s_plStamp != 0 && (DWORD)(now - s_plStamp) < (DWORD)PIPE_LIGHT_WINDOW_MS)
		return;
	dbglog("[PipeLights] n=%d dir0=(%.3f,%.3f,%.3f) col0=(%.3f,%.3f,%.3f) anyNaN=%d anyZero=%d pin=%d",
		s_plWndN,
		s_plLastDir[0], s_plLastDir[1], s_plLastDir[2],
		s_plLastCol[0], s_plLastCol[1], s_plLastCol[2],
		s_plWndNaN, s_plWndZero, Lights_DirPinMode());
	s_plStamp = now ? now : 1u;
	s_plWndN = 0;
	s_plWndNaN = 0;
	s_plWndZero = 0;
	s_plWndHaveCol = false;
	s_plWndHaveDir = false;
}

// NaN has no ordering: v==v is false only for NaN. Inf fails the finite
// magnitude bound in pipeLightNonFinite().
static bool
pipeLightNaN(float v)
{
	return !(v == v);
}

static bool
pipeLightNonFinite(float v)
{
	return !(v == v) || v > 3.402823466e+38f || v < -3.402823466e+38f;
}

// Uploaded light COLOUR sanitize: NaN -> 0, clamp to [0,16].
// Only fires on non-finite / out-of-range game memory; sane frames unchanged.
static int
pipeLightSanitizeColor(float *c)
{
	int fixed = 0;
	for(int i = 0; i < 3; i++){
		if(pipeLightNaN(c[i])){ c[i] = 0.0f; fixed++; }
		else if(c[i] < 0.0f){ c[i] = 0.0f; fixed++; }
		else if(c[i] > 16.0f){ c[i] = 16.0f; fixed++; }
	}
	return fixed;
}

// Uploaded light DIRECTION sanitize: NaN -> 0, bound each component to
// [-16,16]. Sane unit vectors (negative sun/moon components included) pass
// through bit-for-bit; clamping components to [0,16] would invert the half
// of the sky a directional light comes from.
static int
pipeLightSanitizeDir(float *c)
{
	int fixed = 0;
	for(int i = 0; i < 3; i++){
		if(pipeLightNaN(c[i])){ c[i] = 0.0f; fixed++; }
		else if(c[i] > 16.0f){ c[i] = 16.0f; fixed++; }
		else if(c[i] < -16.0f){ c[i] = -16.0f; fixed++; }
	}
	return fixed;
}

// --- shared cores -------------------------------------------------------

// Register index gate: a per-pipe register map mistake (negative or past the
// VS/PS float-constant file) would be a silent no-op/error in RW, so bound it
// once and report it instead of writing an out-of-range slot.
static bool
pipeLocOk(int loc)
{
	if(loc >= 0 && loc <= 255)
		return true;
	if(dbglog_first("pipe_lights_loc"))
		dbglog("[PipeLightsFix] out-of-range shader constant loc=%d (write skipped)", loc);
	return false;
}

// Single register write: VS or PS depending on `pixel`.
static void
pipeUploadConst(bool pixel, int loc, const float *v)
{
	if(!pipeLocOk(loc))
		return;
	if(pixel)
		RwD3D9SetPixelShaderConstant(loc, (void*)v, 1);
	else
		RwD3D9SetVertexShaderConstant(loc, (void*)v, 1);
}

// Finite test for the local transform matrix (rejects NaN/Inf; ordered
// comparisons are false for NaN). Same idiom as pipeline_transform's pipeXf.
static bool
pipeLightMatrixFinite(const RwMatrix *m)
{
	const float *f = (const float *)m;
	for(int i = 0; i < 12; i++)
		if(!(f[i] <= 1e30f && f[i] >= -1e30f))
			return false;
	return true;
}

static void
pipeUploadZeroCore(bool pixel, int loc)
{
	static float z[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	pipeUploadConst(pixel, loc, z);
}

// One core for all light colour/direction uploads.
//   color  : upload light->color (else the frame "at" vector)
//   force  : skip the rpLIGHTLIGHTATOMICS gate (colour/direction)
//   pixel  : write PS constants instead of VS
//   local  : if non-null, transform the at vector by this matrix
//   invert : negate the at vector and leave w untouched (Inv variant,
//            which also has no atomics gate)
static void
pipeUploadLightCore(RpLight *light, int loc, bool color, bool force,
	bool pixel, RwMatrix *local, bool invert)
{
	pipeLightsReceiptTick();
	if(!light){ pipeUploadZeroCore(pixel, loc); return; }
	bool use = force || invert ||
		(RpLightGetFlags(light) & rpLIGHTLIGHTATOMICS);
	if(!use){ pipeUploadZeroCore(pixel, loc); return; }
	float c[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	if(color){
		c[0] = light->color.red;
		c[1] = light->color.green;
		c[2] = light->color.blue;
		c[3] = 1.0f;
	}else{
		RwFrame *lf = RpLightGetFrame(light);
		if(!lf){ pipeUploadZeroCore(pixel, loc); return; }
		// RwFrameGetLTM can return NULL on a detached frame; derefing it
		// through RwMatrixGetAt would fault. Zero-upload like a NULL frame.
		RwMatrix *ltm = RwFrameGetLTM(lf);
		if(!ltm){ pipeUploadZeroCore(pixel, loc); return; }
		RwV3d *at = RwMatrixGetAt(ltm);
		// A non-finite local matrix would poison the transformed direction;
		// fall back to the untransformed at vector instead (logged once).
		const bool localBad = local && !pipeLightMatrixFinite(local);
		if(localBad){
			if(dbglog_first("pipe_lights_localbad")){
				s_plFixedTotal++;
				dbglog("[PipeLightsFix] local matrix non-finite - using raw light direction");
			}
		}
		if(local && !localBad)
			RwV3dTransformVector((RwV3d*)c, at, local);
		else{
			c[0] = at->x;
			c[1] = at->y;
			c[2] = at->z;
		}
		if(invert){
			c[0] = -c[0];
			c[1] = -c[1];
			c[2] = -c[2];
		}else
			c[3] = 1.0f;
	}
	// Sanity (raw values first, for the receipt): NaN can reach here from
	// game memory - pExtraDirectionals are built from CPointLights entries
	// (0xC3F0E0), which the FP collector and pointLightSat already have to
	// reject as non-finite, and a light frame LTM can carry a bad transform.
	bool bad = false, zero = true;
	for(int i = 0; i < 3; i++){
		if(pipeLightNonFinite(c[i])) bad = true;
		if(c[i] != 0.0f) zero = false;
	}
	int fixed = color ? pipeLightSanitizeColor(c) : pipeLightSanitizeDir(c);
	if(fixed){
		s_plFixedTotal += fixed;
		if(dbglog_first("pipe_lights_fix"))
			dbglog("[PipeLightsFix] nan=%d", s_plFixedTotal);
	}
	// Window accumulators (reset on emit).
	s_plWndN++;
	if(bad) s_plWndNaN = 1;
	if(zero) s_plWndZero = 1;
	if(color && !s_plWndHaveCol){
		s_plLastCol[0] = c[0]; s_plLastCol[1] = c[1]; s_plLastCol[2] = c[2];
		s_plWndHaveCol = true;
	}
	if(!color && !s_plWndHaveDir){
		s_plLastDir[0] = c[0]; s_plLastDir[1] = c[1]; s_plLastDir[2] = c[2];
		s_plWndHaveDir = true;
	}
	pipeUploadConst(pixel, loc, c);
}

// --- material / zero ----------------------------------------------------

void
pipeUploadMatCol(int flags, RpMaterial *m, int loc)
{
	static float white[4] = { 1.0, 1.0, 1.0, 1.0 };
	if(!pipeLocOk(loc))
		return;
	// NULL material (or modulate flag without a material) -> white, not a
	// NULL deref on m->color.
	if((flags & rpGEOMETRYMODULATEMATERIALCOLOR) && m){
		RwRGBAReal color;
		RwRGBARealFromRwRGBA(&color, &m->color);
		RwD3D9SetVertexShaderConstant(loc, &color, 1);
	}else
		RwD3D9SetVertexShaderConstant(loc, white, 1);
}

void
pipeUploadZero(int loc)
{
	pipeUploadZeroCore(false, loc);
}

void
pipeUploadZeroPS(int loc)
{
	pipeUploadZeroCore(true, loc);
}

// --- light colour -------------------------------------------------------

void
pipeUploadLightColor(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, true, false, false, nullptr, false);
}

void
pipeUploadLightColorForce(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, true, true, false, nullptr, false);
}

void
pipeUploadLightColorPS(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, true, false, true, nullptr, false);
}

void
pipeUploadLightColorForcePS(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, true, true, true, nullptr, false);
}

// --- light direction ----------------------------------------------------

void
pipeUploadLightDirection(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, false, false, false, nullptr, false);
}

void
pipeUploadLightDirectionForce(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, false, true, false, nullptr, false);
}

void
pipeUploadLightDirectionPS(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, false, false, true, nullptr, false);
}

void
pipeUploadLightDirectionForcePS(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, false, true, true, nullptr, false);
}

void
pipeUploadLightDirectionLocal(RpLight *light, RwMatrix *m, int loc)
{
	pipeUploadLightCore(light, loc, false, false, false, m, false);
}

void
pipeUploadLightDirectionInv(RpLight *light, int loc)
{
	pipeUploadLightCore(light, loc, false, false, false, nullptr, true);
}
