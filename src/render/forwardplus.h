#pragma once

struct ClusterLight {
	float x, y, z;        // world position
	float radius;          // attenuation radius (world units)
	float r, g, b;         // color (linear, pre-multiplied by intensity)
	float intensity;       // brightness multiplier
};

// Call each frame before rendering — collects lights, culls to tiles, uploads to GPU
void ForwardPlus_CullAndUpload(void);

// Call on DLL_PROCESS_DETACH and device reset
void ForwardPlus_ReleaseResources(void);

// Call from vehicle/building pipe render callbacks to set cluster constants
void ForwardPlus_SetConstants(void);

// ---- vehicle-path street-lamp / headlight energy (see
// docs/reports/vehicle-lamp-lighting.md) ----
// The game's CPointLights (street lamps, traffic signals, sirens) are authored
// as SPRITE colours, not as radiometric radiance: the shared upload encodes a
// light as rgb*(r+g+b) and the shader then applies the (1-d/r)^2 window, /PI
// and kD. A lamp 6-9 m above a car leaves ~0.5-2% linear on the car body -
// invisible next to the night ambient, while the road under the same lamp is
// covered by the game's additive ground-pool sprite and therefore reads lit.
// The vehicle paths now upload the SAME light list normalised + gained:
//   col = rgb * gain   (no rgb*(r+g+b) self-square, so brightness tracks the
//                       authored colour instead of its square -> no light
//                       feels randomly brighter than another)
// The building/road path keeps ForwardPlus_SetConstants() unchanged (gain 1 =
// legacy rgb*intensity encoding), so its accepted look is bit-identical.
// VEH_CLUSTER_LAMP_GAIN (src/skygfx.h, single owner) is the sprite->radiance
// conversion for vehicles; 8.0 puts a lamp directly overhead at ~+0.10-0.20
// linear on white paint.

// Same as ForwardPlus_SetConstants() with an explicit per-light gain for the
// upload (1.0 = building/legacy encoding). The frame cache is keyed on the
// gain so a vehicle/building interleave re-publishes the block instead of
// reusing the other path's encoding.
void ForwardPlus_SetConstantsGain(float gain);

// Vehicle headlight emitter (vehicle-to-vehicle spill). SA never registers
// vehicle headlights in CPointLights (the vanilla headlight pool is a flat
// CShadows decal on the ground plane), so no cluster light represents a car's
// headlights. The vehicle pipe submits ONE light per vehicle per frame (keyed
// on the vehicle clump, so left/right lens meshes collapse to one); the next
// frame's CollectLights appends it to the cluster list with intensity 0 (so
// the building/road upload, which uses rgb*intensity, drops it -> vehicles
// only) and the vehicle gain upload turns it into rgb*gain.
// x,y,z = world position; dir is unused by the point-light resolver and kept
// for future spot support; r,g,b are the EFFECTIVE (post-gain) colour.
void ForwardPlus_SubmitVehicleLight(const void *key, float x, float y, float z,
                                    float dx, float dy, float dz,
                                    float radius, float r, float g, float b);

// Call from the POST-RENDER stage (after the scene, before the next frame's
// cull) to draw the cluster/tile debug overlay. Self-gated on forwardPlusDebug
// and forwardPlusEnable; returns before touching D3D when the view is off.
void ForwardPlus_DrawClusterDebug(void);

// ---- cluster/forward-plus per-light shadow tier (shadow overhaul lane) ----
// Design: docs/reports/shadow-system-mcla-rage.md section 4. Tier is composed
// by the shadow resolver (shadow_system.cpp -> Shadows_ConfigureFromIni) from
// config->clusterShadowTier; 0 = off (shipped default), 1 = projected/stencil
// per cluster spot (drives the EXISTING shadowContract stencil machinery -
// kStencilPassAddr, the plan for which is in the report), 2 = per-light small
// maps (documented stub: D3D9 RT switches per light are too expensive under
// SM3.0 for the cluster count; see report section 4). No consumer reads the
// tier yet (compile-safe stub): the setter only stores + receipts so the
// config surface and the menu can land ahead of the stencil drive.
int  ForwardPlus_ShadowTier(void);
void ForwardPlus_SetShadowTier(int tier);
