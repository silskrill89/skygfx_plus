#pragma once
#include "vehicle_state.h"

// vehicle_glass.h - role contract: the glass/lens/light-mesh path helpers.
//
// Split from vehiclePipe.cpp (pure move). vehicle_glass.cpp owns:
//   * the per-stage sampler tuple save/restore used by the glass and light
//     draws, and the env/IBL sampler guard (point-filter block-grid fix),
//   * the headlight/taillight lens-mesh state probe (throttled receipt),
//   * the glass/light/tire MESH CLASSIFICATION decision (vehClassifyMesh),
//   * the glass/light SAMPLER PLAN decision (vehPlanGlassSamplers),
//   * the glass/light per-mesh state HAND-BACK (vehGlassHandBack).
//
// The public CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2 callback stays
// in vehiclePipe.cpp and keeps every actual draw and render-state force; it
// calls the helpers below for the decisions and acts on the returned structs.

// legacyFaithful master switch (docs/reports/legacy-faithful-plan.md §2.5):
// true => the vanilla SA path runs and every vehicle sub-gate skips its
// divergence; false (default, config->legacyFaithful == 0) => today's
// behaviour. Single owner of the predicate for the vehicle files.
bool vehLegacyFaithful(void);

struct VehSamplerState {
	DWORD min, mag, mip, addrU, addrV;
	bool valid;	// false: no device / a Get failed (fields pre-seeded)
};

void vehSamplerGet(int stage, VehSamplerState *s);
void vehSamplerSet(int stage, const VehSamplerState *s);
bool vehForceEnvSampler(IDirect3DDevice9 *dev, DWORD stage, bool clampAddr);
void vehiclePipe_logLightState(RpMaterial *material, bool isHeadlight,
	bool isTaillight, int hasAlpha, void *ps);

// ---------------------------------------------------------------------------
// Mesh classification - the glass/light/tire decision for ONE mesh.
//
// Pure decision: no draw, no render-state write. The callback acts on it.
// The [VehGlass2] guard receipts are emitted here, at the moment of
// demotion, with the same throttle keys as before.
// ---------------------------------------------------------------------------
enum VehMeshPath {
	VEHMESH_OPAQUE = 0,	// neither window nor lens: tyre / opaque paths
	VEHMESH_GLASS,		// window glass -> Glass_Vehicle (glass params)
	VEHMESH_LIGHT		// head/tail lens -> Glass_Vehicle (lens params)
};

struct VehMeshClass {
	VehMeshPath path;	// which Glass_Vehicle parameter set, if any
	bool isHead;		// headlight lens (only set when path == VEHMESH_LIGHT)
	bool isTail;		// taillight lens (only set when path == VEHMESH_LIGHT)
	bool isTire;		// Rubber_Vehicle_Modern tyre path
	bool skip;		// zero material alpha and not glass/light: drop mesh
	bool glassDemoted;	// ghost-car guard moved a glass candidate to opaque
};

// Inputs are the per-mesh values the callback already computes:
//   material     - the mesh material (colour alpha, texture, surface props)
//   texName      - material->texture->name, "" when untextured
//   surfType     - memoized VehShaders_GetSurfaceType(texName)
//   hasAlpha     - vertexAlpha != 0 || material alpha != 255
//   vertexAlpha  - raw instancedData->vertexAlpha (receipts only)
//   modelIndex   - VehShaders_GetModelIndex(object) (receipts only)
//   nodeName     - GetFrameNodeName(atomic frame); vanilla routes any atomic
//                  whose node name starts "windscreen" (case-insensitive) to
//                  the glass/alpha path even when matA == 255
//                  (VehicleModelInfo.cpp:948-972)
//   atomic       - owning atomic (optional, NULL = unknown). The shared
//                  vehiclelights128 atlas is one chassis mesh/material set, so
//                  its front/rear side is resolved from the material's mesh
//                  centroid in model space (front = +Y).
VehMeshClass vehClassifyMesh(RpMaterial *material, const char *texName,
	int surfType, bool hasAlpha, RwUInt32 vertexAlpha, int modelIndex,
	const char *nodeName, RpAtomic *atomic = NULL);

// ---------------------------------------------------------------------------
// Sampler plan for the glass/light draw. The callback performs the binds and
// the vehForceEnvSampler calls; this only says which guards apply.
// ---------------------------------------------------------------------------
struct VehGlassSamplerPlan {
	bool bindEnv;	// bind the env map on s1 (never during the spheremap pass)
	bool clampEnv;	// force CLAMP addressing on s1 (false: keep the asset's)
	bool bindIbl;	// bind the IBL probe on s3
	bool clampIbl;	// force CLAMP addressing on s3 (tiny probe, full screen)
	bool fillSky;	// fill c28 skyParams from the timecycle (else explicit 0)
};

VehGlassSamplerPlan vehPlanGlassSamplers(bool isLight, bool spheremap, bool indoor);

// ---------------------------------------------------------------------------
// Alpha/blend bundle the glass/light draw forces (ALPHABLENDENABLE + factors +
// BLENDOP + ALPHATESTENABLE/ALPHAFUNC/ALPHAREF + VERTEXALPHAENABLE, plus the
// rw TEXTUREADDRESS it forces to WRAP). Captured BEFORE any draw force across
// all three layers (rw cache / RW driver cache / raw device) and handed back
// exactly after the draw, including on the fenced fault path.
// ---------------------------------------------------------------------------
struct VehGlassAlphaState {
	RwUInt32 rwVtxAlpha, rwSrc, rwDst, rwAFunc, rwARef, rwAddr;	// L1 rw cache
	DWORD drvBlend, drvSrc, drvDst, drvOp;	// L2 RW driver cache
	DWORD drvATest, drvAFunc, drvARef;
	DWORD devBlend, devSrc, devDst, devOp;	// L3 raw device (evidence only)
	DWORD devATest, devAFunc, devARef;
};

// L3 device bundle read mid-draw (after the forces, before the draw) for the
// [Glass] receipt.
struct VehGlassDeviceBundle {
	DWORD blend, src, dst, op, atest, afunc, aref;
};

void vehGlassAlphaSave(VehGlassAlphaState *s);
void vehGlassAlphaReadDevice(VehGlassDeviceBundle *b);

// Hand the glass/light draw's forced state back to the exact saved bundle
// (rw cache + RW driver + raw device), emit the bounded [Glass] receipt
// (first 16 draws of the run: class= blend= atest= af= aref= restored=%d) and
// the glass final receipts.
void vehGlassHandBack(const VehGlassAlphaState *saved,
	const VehGlassDeviceBundle *during, const char *className,
	const char *texName);

// Drop the per-mesh receipt stashes (texName pointers) on device reset /
// device swap. Called from ReleaseVehiclePipeCaches (vehicle_env.cpp).
void vehGlassInvalidateCaches(void);
