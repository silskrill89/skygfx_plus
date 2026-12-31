#pragma once
#include "skygfx.h"

// pipeline_state.h - role contract: the three-layer render-state doctrine.
//
// L1 rw cache (RwRenderStateSet) / L2 RW D3D9 driver cache
// (RwD3D9SetRenderState, applied[]-gated flush) / L3 raw device
// (IDirect3DDevice9::SetRenderState). pipeline_state.cpp owns:
//   * the park-then-target primitives (pipeRwParkSet / pipeL2ParkSet) and the
//     verified raw pin pipeL3Set with its raw-write epoch,
//   * the D3D<->rw twin map and the cull domain map,
//   * pipeDeviceStateSet (the single chokepoint for foreign raw writes),
//   * the redundant-state filter (StateBlockKey + FNV-1a direct-mapped
//     cache) consulted by pipeDeviceStateSet and invalidated by the epoch,
//   * the cull-mode guard (pipeForce/Enter/ExitCullMode),
//   * the alpha/blend guard (pipeEnter/ExitAlphaMode, the alpha pin, the
//     canonical raw-only alpha block) and pipeAlphaFuncToD3D,
//   * the read-only shadow-pass stencil/depth probe,
//   * pipeApplyWorldBaseline (canonical frame-boundary state).
//
// The public primitives stay declared in skygfx.h. Declared here: the
// cross-TU helpers consumers currently extern locally (main.cpp,
// buildingPipe.cpp, vehiclePipe.cpp, chars.cpp).

// Raw-write epoch: every real L3 device write bumps it; a pin proof is only
// valid while the epoch is unchanged. The bump stays file-static in
// pipeline_state.cpp (state + alpha pins share this one TU).
unsigned pipeRawEpoch(void);

// rw alpha-test function -> D3DCMPFUNC (the ONE audited conversion point).
RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);

// True while the L2 raw-only alpha block still holds its canonical values.
bool pipeAlphaRawBlockClean(void);

// Look a D3D state up in the one twin table and normalise into the rw domain.
bool pipeRwTwinValue(D3DRENDERSTATETYPE d3d, DWORD value,
                     RwRenderState *rwState, RwUInt32 *rwValue);

// Read-only stencil/depth probe for the game's shadow passes.
void pipeProbeShadowState(const char *tag);

// Explicitly drop the 64-entry redundant-state block cache. A device Reset
// re-creates every device state at once, so no block cached against the
// pre-Reset device can be trusted. Called from the postfx Reset hook before
// the original Reset runs (the frame-boundary baseline also drops it).
void PipelineState_DropStateBlockCache(const char *why);

// SKYGFX_QUALITY tier (shaders/include/quality.hlsli) mirrored on the CPU
// side, derived from [SkyGfx] qualityPreset (load-time INI key, 0..3):
//   0=LOW  1=MEDIUM  2=HIGH  3=ULTRA   (absent/other -> HIGH, the HLSL default)
// CPU consumers of the tier (e.g. the Forward+ culler, whose SFX_CLUSTER_LIGHTS
// half is compiled out below HIGH) use this instead of guessing.
int SkygfxQualityTier(void);
