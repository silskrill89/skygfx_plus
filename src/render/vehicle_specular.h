#pragma once
#include "vehicle_state.h"

// vehicle_specular.h - role contract: the specular/BRDF constant surface.
//
// Split from vehiclePipe.cpp (pure move). vehicle_specular.cpp owns the
// per-draw constant uploads that feed the specular/BRDF terms:
//   * the directional light block (uploadLights / uploadNoLights),
//   * the untextured-material fallback and the material-colour upload,
//   * the common material setup (vehiclePipe_setupMaterial),
//   * the Xbox material path (SetupMaterial_Xbox) and its ambient floor.
//
// Register layouts are per-pipe contracts - see the register map in
// vehicle_state.h and AGENTS.md before adding an uploader here.

// OLD
enum {
	LOC_World = 0,
	LOC_View = 4,
	LOC_Proj = 8,
	LOC_WorldIT = 12,
	LOC_Texture = 16,
	LOC_matCol = 20,
	LOC_reflData = 21,
	LOC_envXForm = 22,
	LOC_sunDir = 23,
	LOC_sunDiff = 24,
	LOC_sunAmb = 25,
	LOC_surfProps = 26,
	LOC_lights = 27,
	LOC_envSwitch = 39,
	LOC_eye = 40,
};

// Env-map colour constant (defined in vehicle_env.cpp).
extern float black4f[4];

void uploadLights(RwMatrix *lightmat);
void uploadNoLights(void);
bool vehMaterialTexMissing(const RpMaterial *m);
RwTexture *vehMaterialTexture(const RpMaterial *m);
RwRGBA vehEffectiveMatColor(const RpMaterial *m);
void vehUploadMatCol(RwUInt32 flags, RpMaterial *m, int loc);
bool vehiclePipe_setupMaterial(RxD3D9InstanceData *inst, RwUInt32 flags,
	RpMaterial **outMaterial, RwBool *outAlpha);
void SetupMaterial_Xbox(RpMaterial *material, RwBool lighting, RwUInt32 flags,
	RwBool blownUp, float specularity);
void VehLiftAmbientToFloor(RwRGBAReal &c, float floorLum);
