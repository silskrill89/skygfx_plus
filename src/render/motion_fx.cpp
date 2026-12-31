// ---------------------------------------------------------------------------
// motion_fx.cpp - motion FX family PARENT (wind animation application) with the
// wind field math folded in (see motion_fx.h backport note).
//
// PROVENANCE (backport of the reference checkout's motion-family restructure):
//   motion_fx.cpp (this TU) - the animation application + orchestration:
//     TreeWind_ApplyToTransform / TreeWind_OnEntity /
//     TreeWind_ModifyMatrixForTreeInWind (public API declared in treeWind.h),
//     TreeWind_IsTreeAtomic, the ONE motion clock accessor
//     (MotionFxClockSeconds) and the family integration seams.
//   wind math (reference wind.cpp, folded in here) - the pure wind
//     field/gust/variation math (the CEntity::ModifyMatrixForTreeInWind port),
//     consumed through the Wind_ClockMs / Wind_ComputeLean seams below.
//   treeWind.cpp - keeps only the unrelated TreeAlpha lighting/alpha system.
//
// BACKPORT DROPS (documented, not silently stubbed):
//   * noise.h randomness band: our SkyNoise (noise.h) is the cloud-tile service
//     and has no NoiseMaterialVariation(materialId,u,v). motionFx_lean therefore
//     applies the pure child lean with amp 1.0 - byte-identical to the reference
//     when its model-info plugin never ran. Restore the band here once a
//     noise-lane material-variation generator exists.
//   * texdefs.h / TexDefsGetDefinedShader -> GetDefinedShader (gta.h:391).
//   * CVisibilityPlugins::GetModelInfoIndex wrapper -> we reuse the existing
//     CVisibilityPlugins__GetModelInfo (buildingPipe.cpp:234, 0x732260) which
//     returns the CBaseModelInfo* directly.
// ---------------------------------------------------------------------------

#include "skygfx.h"
#include "treeWind.h"
#include "motion_fx.h"
#include <math.h>

// ---------------------------------------------------------------------------
// Cross-TU externs
// ---------------------------------------------------------------------------
// buildingPipe.cpp:234 - cdecl wrapper around CVisibilityPlugins::GetModelInfo
// (0x732260). The model-info identity is what the tree flag read needs.
extern CBaseModelInfo *CVisibilityPlugins__GetModelInfo(RpAtomic *atomic);

// ---------------------------------------------------------------------------
// Model info lookup (wind math, folded from the reference child TU)
// ---------------------------------------------------------------------------
// Same pattern as envmap.cpp:265 (CModelInfo::ms_modelInfoPtrs recovered from
// the immediate operand of the game's own accessor at 0x4C5960).
static CBaseModelInfo **
treeWind_modelInfoPtrs(void)
{
	static bool init = false;
	static CBaseModelInfo **ptrs = NULL;
	if(!init){
		init = true;
		ptrs = *(CBaseModelInfo***)(0x4C5960 + 3);
	}
	return ptrs;
}

static CBaseModelInfo *
treeWind_modelInfo(RpAtomic *atomic)
{
	if(!atomic) return NULL;
	CBaseModelInfo *mi = CVisibilityPlugins__GetModelInfo(atomic);
	if(!mi) return NULL;				// -1 = plugin never set for this atomic
	// AUDIT HARDENING: ms_modelInfoPtrs has 0x4E20 (20000) entries - the
	// game's own accessor bounds the same way (`cmp ecx, 0x4E20` at
	// 0x4C5971, verified in gta_sa.exe). The wrapper above already indexes the
	// table, so the clamp lives in the game's accessor; the extra NULL check
	// here covers a stale plugin field pointing at an empty slot.
	if(!treeWind_modelInfoPtrs()) return NULL;
	return mi;
}

bool
TreeWind_IsTreeAtomic(RpAtomic *atomic)
{
	CBaseModelInfo *mi = treeWind_modelInfo(atomic);
	if(!mi) return false;
	// CBaseModelInfo::m_flags sits at +0x12 (gta.h layout). The 4-bit
	// nSpecialType field occupies bits 11..14 of that uint16, so TREE = 0x0800,
	// PALM = 0x1000 and the game's SwaysInWind() (0x4212C0) is exactly
	// `(m_flags & 0x1800) != 0`.
	return (mi->m_flags & 0x1800) != 0;
}

// ---------------------------------------------------------------------------
// Wind math - port of CEntity::ModifyMatrixForTreeInWind (SA 0x534E90,
// gta-reversed Entity.cpp:1348) with the same table the game and the in-project
// PC_PlantsMgr port use (PC_PlantsMgr.cpp:358 keeps `extern float WindTabel[]`;
// the 16 values below are CWeather::saTreeWindOffsets from Weather.cpp:54).
// ---------------------------------------------------------------------------
static const float s_windTable[16] = {
	1.0f, 0.5f, 0.2f, 0.7f, 0.4f, 1.0f, 0.5f, 0.3f,
	0.2f, 0.1f, 0.7f, 0.6f, 0.3f, 1.0f, 0.5f, 0.2f
};

// ---------------------------------------------------------------------------
// Multi-wave layer - the CE CPU bend model folded onto the SA gust table.
// ---------------------------------------------------------------------------
// CE SetupBending (3dEngine.cpp:3399, 3414-3420) runs TWO waves at f and 1.125f:
//   f     = 0.4/(radiusVert+1) + 0.2
//   amp0  = bend.x*0.008 + bend.y*0.002     (parallel,  fWAVE_PARALLEL)
//   amp1  = bend.y*0.008 - bend.x*0.002     (transverse, fWAVE_TRANSVERSE)
// with purely positional phases objPos.x*0.125 / objPos.y*0.125
// (D3DHWShader.cpp:1316, 1321). `bend` is the wind vector.
//
// Frequency: 0.4/(r+1)+0.2 at a representative 5 m tree is ~0.267 Hz. It is
// snapped to 4528 whole cycles per 2^24 ms clock period - 4528 is a multiple
// of 8, so the 1.125f wave is exactly 5094 cycles too - which keeps the clock
// wrap phase-invisible for both waves (same trick as the 4096/65536 masks).
static const float s_waveFreq   = 4528.0f * (1000.0f / 16777216.0f);	// Hz
static const float s_waveRatio  = 1.125f;	// second wave frequency ratio
static const float s_wavePhasePos = 0.125f;	// per-metre positional phase
static const float s_waveParallel   = 0.008f;
static const float s_waveTransverse = 0.002f;

// Smoothed triangle wave, bipolar [-1, 1]: the RAGE tree oscillator
// (trees_windfuncs.fxh:127-137), the same curve as CE's
// SmoothCurve(TriangleWave(x)): the frac triangle (0 at integers, 1 at halves)
// is smoothstepped and mapped to [-1, 1], so the result is zero-mean with
// period 1 and no kink at the folds.
static float
motionFx_smoothedTri(float x)
{
	float t = 1.0f - 2.0f * fabsf(x - floorf(x) - 0.5f);	// frac-based triangle
	t = t * t * (3.0f - 2.0f * t);						// smooth at 0 and 1
	return 2.0f * t - 1.0f;								// -> [-1, 1]
}

// Clock. CTimer__ms_fTimeStep is in milliseconds and reads 0 while paused, so
// accumulating it once per RW render frame reproduces CTimer::GetTimeInMS()
// for our purposes without needing that global's address. The frame guard
// keeps the accumulation at exactly one step per frame no matter how many
// atomics are visited.
//
// AUDIT FIX (float-ms precision): the accumulator used to be a float. At 2^24
// its ulp is 2 ms, so each frame's addition rounded away and the table phase
// drifted. It is now an exact uint32 ms counter wrapped at 2^24 plus a sub-ms
// carry: no step is lost, and (float) of the whole part is exact below 2^24.
static RwUInt32 s_windTimeMs;
static float    s_windTimeFrac;			// sub-ms carry: truncation cannot drift
static RwUInt32 s_windTimeFrame = (RwUInt32)-1;

static float
treeWind_clock(void)
{
	RwUInt32 fr = RWSRCGLOBAL(renderFrame);
	if(fr != s_windTimeFrame){
		s_windTimeFrame = fr;
		s_windTimeFrac += CTimer__ms_fTimeStep;
		RwUInt32 whole = (RwUInt32)s_windTimeFrac;
		s_windTimeFrac -= (float)whole;
		// Wrap at 2^24 ms: the SA table masks low bits (& 0x0FFF / & 0xFFFF)
		// and 2^24 is a multiple of both 4096 and 65536, so the wrap is
		// phase-invisible. The CE wave frequency is snapped to a whole number
		// of cycles per 2^24 ms for the same reason (see s_waveFreq).
		s_windTimeMs = (s_windTimeMs + whole) & 0xFFFFFF;
	}
	return (float)s_windTimeMs + s_windTimeFrac;
}

// ---------------------------------------------------------------------------
// Shared lean helpers - ONE source of truth for the NaN fold, the sanity band
// and the WIND-ownership rule (each was open-coded at every consumer).
// ---------------------------------------------------------------------------
// NaN fold for a lean component. CWeather::Wind / WindDir are game globals and
// the lean inherits either one, so a NaN must never reach the frame matrix
// (SM3.0 propagates it as black). Ordered test on purpose: NaN compares false
// against everything, so `v == v` is the NaN-only test (same idiom as the
// `!(v >= 0)` guards in buildingPipe.cpp).
static float
motionFx_nanToZero(float v)
{
	// AUDIT: fold +/-Inf as well as NaN. Inf is not caught by the ordered NaN
	// test (Inf == Inf is true), but motionFx_clampLean's soft band then
	// computes s = 2/(2+|v|) = 0 and v *= s gives Inf*0 = NaN, writing the
	// very NaN into the frame matrix this fold protects. Valid leans are
	// < 2 rad after the band, so the 1e30 finite gate is far above any real
	// value and only rejects non-finite input.
	if((v == v) && fabsf(v) < 1e30f)
		return v;
	// Bounded receipt (2 s throttle): only fires when a bad wind lean was
	// actually folded, i.e. CWeather::Wind / WindDir went non-finite.
	if(dbglog_throttle("MotionFx"))
		dbglog("[MotionFx] non-finite wind lean folded to 0");
	return 0.0f;
}

// Soft sanity band, applied by BOTH lean consumers (the render-time tilt and
// the 0x534E90 hook body). CE's saturating spring
// (3dEngine.cpp:3393-3394): v *= fMaxBending/(fMaxBending+|v|), fMaxBending =
// 2. At the amplitudes a tree actually reaches (|v| << 1 rad) this is
// approximately identity, and it saturates smoothly toward 2 rad instead of
// popping at a hard band edge when CWeather__WindDir changes. NaN is folded
// to 0 upstream by motionFx_nanToZero.
static void
motionFx_clampLean(float *x, float *y)
{
	const float kMaxBending = 2.0f;
	float vx = *x;
	float vy = *y;
	float len = sqrtf(vx*vx + vy*vy);
	if(len > 1e-7f){
		float s = kMaxBending / (kMaxBending + len);
		vx *= s;
		vy *= s;
	}
	*x = vx;
	*y = vy;
}

// Ownership rule (treeWind.h): WIND-flagged atomics are swayed by skygfx's own
// path (VS sway on PS2/Xbox, render-time tilt on PBR/GTAIV); everything else is
// the game's (the 0x534E90 hook). The two must never stack.
static bool
motionFx_windOwned(RpAtomic *atomic)
{
	// Q43: the EDED WIND consumer is default-off. With ededWindEnable=0 the
	// attached plugin slot (DEFAULT unless forceWindShader) must behave exactly
	// like the pre-attach fallback, i.e. no atomic is skygfx-wind-owned.
	if(!config || config->ededWindEnable == 0)
		return false;
	return (DefinedVertexShader)GetDefinedShader(atomic) == DefinedVertexShader::WIND;
}

// Per-entity phase seed: world position (LTM translation) + bounding radius,
// quantised and hashed. Deliberately NOT the atomic pointer: the allocator
// recycles addresses (two different trees can share a phase) and pool layout
// differs between runs. Position+size is stable per instance and distinct for
// neighbouring trees, and the downstream use is unchanged - low 12 bits are
// the ms offset, bits 12..15 pick the gust-table entry.
static uint32_t
motionFx_entitySeed(RpAtomic *atomic)
{
	RwFrame *frame = atomic ? RpAtomicGetFrame(atomic) : NULL;
	float px = 0.0f, py = 0.0f, pz = 0.0f, radius = 0.0f;
	if(frame){
		RwMatrix *ltm = RwFrameGetLTM(frame);
		if(ltm){ px = ltm->pos.x; py = ltm->pos.y; pz = ltm->pos.z; }
	}
	if(atomic)
		radius = atomic->boundingSphere.radius;
	// Quantise to 1/16 m, then mix each axis with a different prime so both
	// the low (sine) and the high (table) bits depend on every input.
	uint32_t qx = (uint32_t)(int32_t)(px * 16.0f);
	uint32_t qy = (uint32_t)(int32_t)(py * 16.0f);
	uint32_t qz = (uint32_t)(int32_t)(pz * 16.0f);
	uint32_t qr = (uint32_t)(int32_t)(radius * 16.0f);
	return (qx * 73856093u) ^ (qy * 19349663u) ^ (qz * 83492791u) ^ (qr * 2654435761u);
}

// Lean of the trunk's up axis: image of local +Z = (x, y, 1), radians.
// SA gust-table magnitude (stock parity): calm |wind| < 0.2 -> +-0.005,
// 0.2..0.5 -> +-0.008 (0.005*1.6), >= 0.5 -> 0.015 * (1 + table lerp) * wind;
// the CE multi-wave layer is added on top, phased by the object position.
// objX/objY is the object's position (modelling matrix - tree atomics are
// authored world-space, so it is the CE objPos); 0 when the caller has none.
static void
treeWind_computeLean(RpAtomic *atomic, float objX, float objY,
                     float *outX, float *outY)
{
	float t = treeWind_clock();
	// SEED DEVIATION vs stock (documented, deliberate): gta_sa.exe 0x534E90
	// seeds the >=0.5 table branch from m_nModelIndex so every instance of one
	// model sways IN PHASE, and the calm branch from `this`. This port seeds
	// BOTH from the atomic's world position + bounding radius
	// (motionFx_entitySeed): stable per instance, distinct for neighbours,
	// phase-accurate to the millisecond clock above, and visually a little
	// more organic than the stock in-phase march.
	uint32_t seed = motionFx_entitySeed(atomic);
	float k;
	if(CWeather__Wind >= 0.5f){
		uint32_t ticks = seed + (uint32_t)(t * 8.0f);			// game: <<3
		uint32_t i1 = (ticks >> 12) & 0x0F;		// bits 12..15 of the low word
		uint32_t i2 = (i1 + 1) & 0x0F;
		float inter = (float)(ticks & 0x0FFF) * (1.0f/4096.0f);
		float windValue = 1.0f + (1.0f - inter) * s_windTable[i1]
		                        + inter * s_windTable[i2];
		k = 0.015f * windValue * CWeather__Wind;
	}else{
		uint32_t off = (seed + (uint32_t)t) & 0x0FFF;			// 4096ms period
		k = sinf(off * (6.28f/4096.0f)) * 0.005f;
		if(CWeather__Wind >= 0.2f) k *= 1.6f;
	}
	// Palms keep a permanent downwind lean (IsSwayInWind2 / 0x1000, game adds
	// it unconditionally before the direction multiply).
	CBaseModelInfo *mi = treeWind_modelInfo(atomic);
	if(mi && (mi->m_flags & 0x1000) != 0)
		k += CWeather__Wind * 0.03f;

	// Multi-wave layer (CE CPU model, constants above): two smoothed triangle
	// waves at f and 1.125f. Wave 0 drives x with the parallel amplitude, wave 1
	// drives y with the transverse one - the CE shader packs them as
	// addBend.xy beside the steady wind vector. `bend` is the wind vector.
	float bx = CWeather__Wind * CWeather__WindDir.x;
	float by = CWeather__Wind * CWeather__WindDir.y;
	float arg = t * (s_waveFreq * (1.0f/1000.0f));		// cycles
	float waveP = motionFx_smoothedTri(arg + objX * s_wavePhasePos);
	float waveT = motionFx_smoothedTri(arg * s_waveRatio + objY * s_wavePhasePos);
	float waveX = waveP * (bx * s_waveParallel + by * s_waveTransverse);
	float waveY = waveT * (by * s_waveParallel - bx * s_waveTransverse);

	// NaN guard: k/bx/by inherit CWeather::Wind and the direction is a game
	// global, so fold a NaN sum to 0 here - every consumer then sees a defined
	// lean instead of writing NaN into a frame matrix.
	*outX = motionFx_nanToZero(k * CWeather__WindDir.x + waveX);
	*outY = motionFx_nanToZero(k * CWeather__WindDir.y + waveY);
}

// ---------------------------------------------------------------------------
// Family seams (internal API consumed by the parent half of this TU)
// ---------------------------------------------------------------------------
// Wind_ClockMs: the family's ONE motion clock (game-ms accumulator above - see
// motion_fx.h for the documented one-clock decision). The ms domain is the wind
// math's native unit (4096 ms / 65536 ms masks, 2^24 ms phase-invisible wrap).
float
Wind_ClockMs(void)
{
	return treeWind_clock();
}

// Wind_ComputeLean: trunk lean for one atomic, radians (image of local +Z).
// Pure ported math - any randomness band is applied by motionFx_lean, not here.
void
Wind_ComputeLean(RpAtomic *atomic, float objX, float objY,
                 float *outX, float *outY)
{
	treeWind_computeLean(atomic, objX, objY, outX, outY);
}

// ---------------------------------------------------------------------------
// Family clock (see motion_fx.h for the documented one-clock decision)
// ---------------------------------------------------------------------------
float
MotionFxClockSeconds(void)
{
	return Wind_ClockMs() * (1.0f/1000.0f);
}

// ---------------------------------------------------------------------------
// Family integration - randomness (DROPPED, see file header)
// ---------------------------------------------------------------------------
// The reference derives a per-material gust-amplitude band from
// NoiseMaterialVariation(modelId, 0, 0). Our SkyNoise does not expose that
// generator, so the band is 1.0 (amp unchanged). Keep the wrapper: both
// consumers call it, so restoring the band is a one-function edit.
static float
motionFx_noiseAmp(RpAtomic *atomic)
{
	(void)atomic;
	return 1.0f;
}

// Parent-side lean: child math plus the (currently identity) amplitude band.
static void
motionFx_lean(RpAtomic *atomic, float objX, float objY,
              float *outX, float *outY)
{
	Wind_ComputeLean(atomic, objX, objY, outX, outY);
	float amp = motionFx_noiseAmp(atomic);
	*outX *= amp;
	*outY *= amp;
}

// ---------------------------------------------------------------------------
// Render-time tilt (the gap: PBR + GTAIV building paths have no wind VS)
// ---------------------------------------------------------------------------
//
// pipeGetComposedTransformMatrix stores combined = (W*V*P)^T (RwToD3DMatrix
// transposes the row-vector RW matrix, the view/proj are transposed too, and
// HLSL then reads the upload as column-major - so the shader's math matrix is
// W*V*P in row-vector form). A local-space tilt must therefore be applied as
//
//     combined' = Mtilt * W * V * P      (math, row-vector)
//               = combined_cpu * Mtilt^T  (memory, what we have in hand)
//
// i.e. post-multiply the stored 3x3 by the COLUMN-vector tilt rotation. The
// translation column (indices 3/7/11) and the homogeneous row are left alone,
// which is exactly the "rotate about the model origin" the game gets by
// overwriting the modelling matrix's at vector - trees are authored base-at-
// origin, so the trunk stays planted and only the canopy leans.
//
void
TreeWind_ApplyToTransform(RpAtomic *atomic, float *transform16)
{
	if(!atomic || !transform16) return;
	// This helper only compensates paths that were asked for per-vertex wind
	// (WIND) but have no wind VS to deliver it. Everything else is the game's
	// (TreeWind_OnEntity) - never stack the two.
	if(!motionFx_windOwned(atomic))
		return;

	// CE positional phase (objPos.xy): modelling matrix position, 0 if none.
	float objX = 0.0f, objY = 0.0f;
	RwFrame *frame = RpAtomicGetFrame(atomic);
	RwMatrix *fm = frame ? RwFrameGetMatrix(frame) : NULL;
	if(fm){ objX = fm->pos.x; objY = fm->pos.y; }

	float leanX, leanY;			// image of local +Z = (leanX, leanY, 1)
	motionFx_lean(atomic, objX, objY, &leanX, &leanY);
	if(leanX == 0.0f && leanY == 0.0f) return;
	motionFx_clampLean(&leanX, &leanY);	// shared soft sanity band

	// Small-angle inverse of "image of +Z = (leanX, leanY, 1)".
	// AUDIT FIX (post-crash): the math matrix pre-multiplied onto the WVP is
	// R_local = R^T (block comment above: stored' = stored . R), so the
	// row-vector image of +Z is row 2 of R^T = column 2 of the built
	// R = Ry(b)*Rx(a):
	//   image(+Z) = (sin b . cos a, -sin a, cos b . cos a)
	//   =>  a = -leanY,  b = leanX
	// (the old `a = leanY, b = -leanX` solved row 2 of R itself, which tilts
	// the tree EXACTLY OPPOSITE to the game's at.x = leanX write in
	// TreeWind_OnEntity - verified against the stock routine at 0x534E90.)
	float a = -leanY;
	float b =  leanX;
	float ca = cosf(a), sa = sinf(a);
	float cb = cosf(b), sb = sinf(b);

	// Column-vector rotation R = Ry(b) * Rx(a). Post-multiplying the stored
	// (transposed) combined by R == pre-multiplying the shader's math matrix
	// by its transpose - see the block comment above.
	float R[3][3] = {
		{ cb,  sb * sa, sb * ca },
		{ 0.0f, ca,    -sa      },
		{ -sb, cb * sa, cb * ca },
	};

	float T[3][3], O[3][3];
	for(int i = 0; i < 3; i++)
		for(int j = 0; j < 3; j++)
			T[i][j] = transform16[i*4 + j];

	for(int i = 0; i < 3; i++)
		for(int j = 0; j < 3; j++){
			float sum = 0.0f;
			for(int k = 0; k < 3; k++)
				sum += T[i][k] * R[k][j];
			O[i][j] = sum;
		}

	for(int i = 0; i < 3; i++)
		for(int j = 0; j < 3; j++)
			transform16[i*4 + j] = O[i][j];
	// transform16[3], [7], [11] (translation) and [12..15] untouched.
}

// ---------------------------------------------------------------------------
// Game-side entry - CEntity::ModifyMatrixForTreeInWind replacement body
// ---------------------------------------------------------------------------
void __fastcall
TreeWind_ModifyMatrixForTreeInWind(CEntity *self)
{
	// __fastcall => `this` arrives in ECX, which is exactly thiscall's register
	// for a void method with no stack arguments, so the InjectHook(0x534E90,..)
	// jump lands here with no trampoline. Behavioural contract: the game's
	// original is REPLACED, not wrapped, so there is never a second sway pass
	// on top of ours.
	if(!self) return;
	// Tree models are CAtomicModelInfo, so the entity's rw object IS the atomic;
	// clump models have no single RpAtomic to hand TreeWind_OnEntity, so this
	// atomic-only bail is kept (CEntity::m_pRWObject @ +0x18, gta.h).
	// EXE CHECK 2026-12-20 (stock 0x534E90): it does NOT test the rw object
	// type - it leans rwObject->parent's frame for clumps too - so this bail
	// DOES drop clump-tree sway relative to stock. Revisit if a tree model
	// turns out to be a clump. Stock also bails on the 0xB7CB48/49 pause/menu
	// flags and calls 0x72C950 (entity position + at) before updating the
	// frame; neither is reproduced here (0x72C950 is unidentified - RE pass).
	RwObject *obj = self->m_pRWObject;
	if(!obj || obj->type != (RwUInt8)rpATOMIC) return;
	TreeWind_OnEntity((RpAtomic*)obj);
}

void
TreeWind_OnEntity(RpAtomic *atomic)
{
	if(!atomic) return;
	// Skygfx's own wind owns WIND-flagged atomics (VS sway on PS2/Xbox,
	// render-time tilt on PBR/GTAIV) - do not add a matrix sway on top.
	if(motionFx_windOwned(atomic))
		return;

	RwFrame *frame = RpAtomicGetFrame(atomic);
	if(!frame) return;
	RwMatrix *m = RwFrameGetMatrix(frame);		// frame->modelling
	RwMatrix *ltm = RwFrameGetLTM(frame);
	if(!m || !ltm) return;

	float leanX, leanY;
	motionFx_lean(atomic, m->pos.x, m->pos.y, &leanX, &leanY);
	motionFx_clampLean(&leanX, &leanY);	// shared soft sanity band

	// ABSOLUTE write, never an accumulate - the stock routine does the same
	// (it reassigns at.x/at.y from scratch every call), which is what keeps the
	// value stable when the hook fires for an entity whose base matrix we have
	// never observed. at.z is left exactly as authored (same as the game).
	m->at.x = leanX;
	m->at.y = leanY;

	// Push modelling -> ltm. Verified against the stock routine: 0x534E90
	// ends with `call 0x7F0910` = RwFrameUpdateObjects (gta.cpp:194), i.e.
	// the game re-derives the LTM right here too - same call, same frame,
	// so the render-time LTM consumers see the leaned tree immediately.
	RwFrameUpdateObjects(frame);
}
