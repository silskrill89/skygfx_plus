#pragma once
#include "skygfx.h"

// CAR_NEO render-state snapshots shared by the env-map span (neo_env.cpp),
// the vehicle passes (neo_render.cpp) and the callback orchestration
// (neoCarpipe.cpp). The helpers are defined in neo_state.cpp; each one
// captures all three state layers (rw cache, RW D3D9 driver pending, raw
// IDirect3DDevice9) and restores every layer from its own saved value.

// ============================================================
// FIX E — three-layer render-state snapshots for CarPipe's env-map
// pass (RenderReflectionScene + RenderEnvTex).
//
// Layers (see the pipeEnterCullMode block comment in
// pipelinecommon.cpp): (1) rw cache RwRenderStateGet/Set, (2) RW D3D9
// driver PENDING cache RwD3D9Get/SetRenderState (flushed pre-draw by
// _rwD3D9RenderStateFlushCache, applied[]-gated), (3) raw
// IDirect3DDevice9 state. The pre-fix code touched these states
// through layer (1) only and restored LITERALS
// (SRCALPHA/INVSRCALPHA/VERTEXALPHA=0) or nothing at all (fog,
// TEXTURERASTER) — a textbook three-layer desync: a caller running
// any other blend inherited the literals, and when the rw cache
// already held a literal the RwRenderStateSet no-ops, so layers
// (2)/(3) kept the mask-pass values forever.
//
// Save-before/restore-after below: every layer gets its OWN saved
// value, so the pass is invisible even when the layers were already
// out of sync on entry. All helpers are POD-only (C2712-safe).
// ============================================================
struct CarFogState3L {
	RwUInt32 rw;    // rwRENDERSTATEFOGENABLE (layer 1)
	RwUInt32 drv;   // D3DRS_FOGENABLE pending (layer 2)
	RwUInt32 dev;   // D3DRS_FOGENABLE device  (layer 3)
};

void carFogSave3L(CarFogState3L *f);

void carFogDisable3L(void);

void carFogRestore3L(const CarFogState3L *f);

struct CarBlendState3L {
	// layer 1 — rw cache
	RwUInt32 vtxRw, srcRw, dstRw;
	RwRaster *rasRw;
	// layer 2 — driver pending
	RwUInt32 vtxDrv, srcDrv, dstDrv;
	// layer 3 — device
	RwUInt32 vtxDev, srcDev, dstDev;
};

void carBlendSave3L(CarBlendState3L *s);

void carBlendRestore3L(const CarBlendState3L *s);

// ============================================================
// FIX (state integrity) - stage-0 texture-stage snapshot for DiffusePass.
//
// DiffusePass forces the six stage-0 color/alpha ops per material (the
// "have to set these after the texture" block) and restored NONE of them:
// the next pass (SpecularPass, the Im2D mask composite, anything drawn
// after the vehicle) inherited this material's MODULATE/DIFFUSE/TEXTURE
// setup. Texture-stage states have no rw cache (RW D3D9 pushes them
// straight to the device), so the raw device is the only layer to save.
// POD-only struct (C2712-safe if ever used under SEH).
// ============================================================
struct CarStage0State {
	DWORD colorOp, colorArg1, colorArg2, alphaOp, alphaArg1, alphaArg2;
};

void carStage0Save(CarStage0State *s);

void carStage0Restore(const CarStage0State *s);

// ============================================================
// FIX (state integrity) - three-layer snapshot for the states
// SpecularPass/RenderCallback force.
//
// Same doctrine as the FIX E block at the top of this file:
//   L1 rw cache        (RwRenderStateGet/Set)
//   L2 RW D3D9 driver  (RwD3D9Get/SetRenderState, pending[] cache)
//   L3 raw device      (d3d9device->Get/SetRenderState)
// Both functions used to save/restore layer 1 only, so a device-side
// drift survived the restore, and their own forced values were pushed
// to layer 1 only - the layers could stay desynced for the rest of the
// frame (the flush is applied[]-gated, so it cannot repair L3).
//
// Restore replays one picked value per state through pipeDeviceStateSet,
// which writes all three layers together (pipelinecommon.cpp). The
// L2/L3 captures are the fallback source when a layer-1 capture is
// outside the rw domain (foreign raw value / failed Get): blend states
// span 1..11, compare funcs 1..8, booleans 0/1, and the D3D layers are
// numerically identical to rw over those domains (no table needed).
// POD-only struct (C2712-safe).
// ============================================================
struct CarSpecState3L {
	// layer 1 - rw cache (rw-domain values)
	RwUInt32 zwriteRw, fogRw, srcRw, dstRw, alphaTestRw, vtxAlphaRw;
	// layer 2 - RW driver pending (D3D-domain values)
	RwUInt32 zwriteDrv, fogDrv, srcDrv, dstDrv, alphaFuncDrv, alphaBlendDrv;
	// layer 3 - raw device (D3D-domain values)
	RwUInt32 zwriteDev, fogDev, srcDev, dstDev, alphaFuncDev, alphaBlendDev;
};

void carSpecSave3L(CarSpecState3L *s);

void carSpecRestore3L(const CarSpecState3L *s);

// SEH-fenced RestoreRawGeomStates for the RenderReflectionScene finally.
void CarCheckedRawGeomRestore(const DWORD *state);
