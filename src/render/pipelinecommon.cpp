
#include "skygfx.h"
#include "diagnostics.h"
#include "noise.h"	// SkyNoise::Init/BindAndUpload (pipeBindNoise)

extern void *overrideIm2dPixelShader;	// postfx.cpp — Im2D override pixel shader dispatch
// pipeBindNoise - single entry point for the universal noise tile.
// Binds the packed utility-noise tile to `samplerStage` (s9 is the project-wide
// reservation) and uploads the shared c49-c52 knob block. Idempotent; null
// device safe. Same seed (1337) and default knobs as the source lineage.
// driveScale (cloud-system.md clash switch, default 1.0): scales the two
// knobs the CloudsPS sprite path erodes with — c49.w (erosion depth, both
// the Worley high band and the legacy-grain low band) and c51.w (densityK,
// how much the field drives the sprite). 0 leaves both at 0, which the
// shader documents as an exact vanilla MODULATE pass-through. Other
// consumers of c49-c52 (only CloudsPS reads them; NoiseTileLive reads
// c52.w) are unaffected by the scaling of .w.
void
pipeBindNoise(int samplerStage, float driveScale)
{
	static bool s_noiseInit = false;
	if(!s_noiseInit){
		SkyNoise::Init(1337u);
		s_noiseInit = true;
	}

	// Null-device safe: nothing to bind and no constants to stamp.
	if(!d3d9device)
		return;

	// Clamp the blend toward vanilla: NaN (from a bad INI write) and
	// negatives both land on 0 = vanilla, >1 clamps to full drive.
	if(!(driveScale > 0.0f))
		driveScale = 0.0f;
	else if(driveScale > 1.0f)
		driveScale = 1.0f;

	float timeSeconds = (float)(GetTickCount() & 0x7FFFFFFFu) * 0.001f;
	unsigned frameIndex = (unsigned)RWSRCGLOBAL(renderFrame);

	float p49[4] = { 8.0f, 4.0f, 0.45f, 0.35f * driveScale };
	float p50[4] = { 16.0f, 32.0f, timeSeconds, (float)frameIndex };
	float p51[4] = { 0.10f, 0.32f, 1.0f, 0.6f * driveScale };
	// c52.w = tile size in texels (Noise.hlsl NoiseTileOK signal).
	float p52[4] = { 0.012f, 0.35f, 0.5f, (float)SkyNoise::UniversalSize() };

	SkyNoise::BindAndUpload(samplerStage, d3d9device, timeSeconds, frameIndex,
	                        p49, p50, p51, p52);

	static float s_lastDriveScale = -1.0f;
	if(driveScale != s_lastDriveScale){
		s_lastDriveScale = driveScale;
		dbglog("[Pipeline] pipeBindNoise: driveScale=%.2f stage=%d size=%d "
		       "c49={%.2f %.2f %.2f %.2f} time=%.3f frame=%u",
		       driveScale, samplerStage, SkyNoise::UniversalSize(),
		       p49[0], p49[1], p49[2], p49[3], timeSeconds, frameIndex);
	}
}
// ============================================================
// Unified PBR constant upload — single source of truth for c22/c23 layout.
// Both vehicle and building pipes MUST call this to avoid param-order bugs.
// CONTRACT: this function is the ONLY legitimate writer of PS c22/c23.
// Never upload those registers by hand — register order is
// {glossiness, specular, ...} (see the per-pipe layouts below).
//
// c22 = {glossiness, specular, pipeParam3, pipeParam4}
// c23 = {pipeParam5, pipeParam6, pipeParam7, 0}
//
// Vehicle:  c22 = {glossiness, specular, specTint, metallicness}
//           c23 = {wheelFlag, noiseScale, edgeBlend, 0}
// Building: c22 = {glossiness, specular, clearcoat, subsurface}
//           c23 = {specularTintR, specularTintG, specularTintB, 0}
// ============================================================
void pipeUploadPBR(float glossiness, float specular, float c22_3, float c22_4,
                   float c23_1, float c23_2, float c23_3)
{
	// c22/c23 are consecutive registers: upload them as ONE 8-float block
	// (count=2) instead of two single-register driver calls.
	float c[8] = { glossiness, specular, c22_3, c22_4, c23_1, c23_2, c23_3, 0.0f };
	RwD3D9SetPixelShaderConstant(22, c, 2);
}
// ============================================================
// Class-proof SEH choke-points — contract documented in skygfx.h.
// POD-only bodies (C2712-safe): no C++ objects with destructors live
// across the __try, so MSVC accepts SEH here and callers (DrawSMAA etc.)
// never need __try in functions that hold C++ locals.
// ============================================================
volatile LONG g_guardDepth = 0;

// Bind a raster as render-target 0. NULL raster fails without SEH; any fault
// inside RwD3D9SetRenderTarget (e.g. CAMERATEXTURE raster with no D3D9
// surface -> null COM vtable read at 0x7F9ECB) is caught, logged with the
// phase tag, and reported as false so the caller fails open.
bool guardedSetRT(RwRaster *ras, const char *phase)
{
	const char *ph = phase ? phase : "?";
	if(!ras){
		if(dbglog_throttle("gsetrt_null"))
			dbglog("[GUARD] guardedSetRT: raster NULL (phase=%s)", ph);
		return false;
	}
	bool ok = true;
	// Single-threaded renderer: plain save/restore of the guard flag and depth,
	// no Interlocked ops. SEH stays only around the risky bind (a bad raster
	// can dereference a null COM surface inside RwD3D9SetRenderTarget).
	LONG outerGuard = g_inGuardedIm2DPass;
	g_guardDepth++;
	g_inGuardedIm2DPass = 1;
	__try {
		RwD3D9SetRenderTarget(0, ras);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] guardedSetRT: FAULT phase=%s code=0x%08X raster=%p",
			ph, GetExceptionCode(), ras);
		ok = false;
	}
	g_inGuardedIm2DPass = outerGuard;
	g_guardDepth--;
	return ok;
}

// Fullscreen Im2D draw (quad + override pixel shader). Pre-checks replace the
// common fault classes (null verts/idx, missing camera, camera not begun yet)
// with cheap false returns; anything else is caught by SEH. Same
// g_inGuardedIm2DPass save/restore semantics as the old inline __try blocks,
// so calling this from inside an already-hoisted guarded region is safe.
bool guardedIm2DRender(void *ps, RwInt32 primType, RwIm2DVertex *verts, RwInt32 numVerts,
                       RwImVertexIndex *indices, RwInt32 numIndices, const char *phase)
{
	const char *ph = phase ? phase : "?";

	if(!verts || !indices || numVerts <= 0 || numIndices <= 0){
		if(dbglog_throttle("gim2d_param"))
			dbglog("[GUARD] guardedIm2DRender: bad params (phase=%s verts=%p idx=%p n=%d/%d)",
				ph, verts, indices, (int)numVerts, (int)numIndices);
		return false;
	}
	if(!Scene.camera){
		if(dbglog_throttle("gim2d_nocam"))
			dbglog("[GUARD] guardedIm2DRender: Scene.camera NULL (phase=%s)", ph);
		return false;
	}
	// Begun-camera gate: Scene.camera can exist before the first
	// RwCameraBeginUpdate; Im2D dispatch dereferences the exe-side camera
	// global at 0xC9BCC0 -> null deref (same Lane G gate as postfx).
	if(*(void**)0xC9BCC0 == NULL){
		if(dbglog_throttle("gim2d_nobegun"))
			dbglog("[GUARD] guardedIm2DRender: camera not begun (phase=%s)", ph);
		return false;
	}

	bool ok = true;
	// Single-threaded renderer: plain save/restore, no Interlocked ops. SEH
	// stays around the native Im2D dispatch (the risky call here).
	LONG outerGuard = g_inGuardedIm2DPass;
	g_guardDepth++;
	g_inGuardedIm2DPass = 1;
	__try {
		overrideIm2dPixelShader = ps;
		RwIm2DRenderIndexedPrimitive((RwPrimitiveType)primType, verts, numVerts, indices, numIndices);
		overrideIm2dPixelShader = nil;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;
		dbglog("[GUARD] guardedIm2DRender: FAULT phase=%s code=0x%08X ps=%p",
			ph, GetExceptionCode(), ps);
		ok = false;
	}
	g_inGuardedIm2DPass = outerGuard;
	g_guardDepth--;
	return ok;
}
