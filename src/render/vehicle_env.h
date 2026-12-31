#pragma once
#include "vehicle_state.h"

// vehicle_env.h - role contract: env-map transforms, reflection profile and
// IBL terms.
//
// Split from vehiclePipe.cpp (pure move). vehicle_env.cpp owns:
//   * the env-map pipeline machinery: atomic env data allocation, the env
//     material dtor guard, env/pc xform computation and the SetupEnv/
//     SetupSpec matrix prep,
//   * the env-map globals other TUs read (betaEnvmaptest, envmap tweaks,
//     black4f),
//   * the ReflectionProfile presets/overrides and the ONE resolver
//     (ResolveReflectionProfile) plus the legacy-callback scalar view
//     (vehResolveLegacyReflScalars / vehScaleIfNot1).
//
// The public reflection setters/getters stay declared in skygfx.h.
//
// EnvMap pipe entry points already declared elsewhere: Env1Xform_PC /
// Env2Xform_PC (skygfx.h), AllocEnvMapPipeAtomicData (gta.h).

struct VehReflLegacyScalars {
	float envIntensity;	// refl.EnvIntensity(): vehEnvIntensity * scale (1.0 default)
	float envShininessMult;	// refl.envShininessMult (1.0 default)
	float envSpecularityMult;// refl.envSpecularityMult (1.0 default)
};

struct ReflectionProfile {
	// ---- env-reflection strength (PS c3.x) ----
	float envIntensityRaw;		// vehEnvIntensity slider value, [0..0.4]
	float envIntensityScale;	// slider -> shader units (x2.5)
	float chromeEnvBoost;		// chrome multiplier on c3.x
	// ---- fresnel / env shaping ----
	float envFresnel;		// legacy Env cb only (envCarVS c21.x -> COLOR1 -> envCarPS lerp weight); no PBR consumer
	float envPower;			// VS c21.y
	float envShininessMult;		// env-map shininess shaping (live: 4 PBR sites + legacy Env)
	float envSpecularityMult;	// PS c44.y
	// ---- IBL / sky ----
	float iblAmbientWeight;		// PS c20.x
	float skyReflect;		// PS c28.w
	// ---- reflection-model gates ----
	float envGlint;			// PS c44.w
	float chromeClearcoat;		// PS c44.x
	float strengthMode;		// PS c44.z (0/1)
	float envFallback;		// PS c20.y (0/1)
	float envMask;			// PS c20.w gate (0/1)
	float wetEnv;			// PS c20.z gate (0/1)
	// ---- chrome material ----
	float chromeThreshold;		// CPU-only by design: chrome-promotion gate in the mesh loop, never a shader register
	float chromeF0;			// PS c22.y
	float chromeGloss;		// PS c22.x
	float chromeMetallic;		// PS c22.w

	// Single place for the slider normalization (was inline at the c3 upload).
	constexpr float EnvIntensity() const { return envIntensityRaw * envIntensityScale; }
};

extern int betaEnvmaptest;
extern float envmap1tweak, envmap2tweak;
extern float black4f[4];
extern RwMatrix carfx_env1Inv, carfx_env2Inv;
extern RwFrame *carfx_env1Frame, *carfx_env2Frame;
extern D3DMATRIX envtexmat;
extern void (*CCustomCarEnvMapPipeline__PreRenderUpdate_orig)(void);

float vehScaleIfNot1(float v, float scale);
void CCustomCarEnvMapPipeline__Init(void);
void CCustomCarEnvMapPipeline__PreRenderUpdate(void);
void CCustomCarEnvMapPipeline__Env1Xform(RwMatrix *envmat,
	CustomEnvMapPipeMaterialData *envData, float *envXform);
void CCustomCarEnvMapPipeline__Env2Xform(RpAtomic *atomic, RwMatrix *envmat,
	CustomEnvMapPipeMaterialData *envData, CustomEnvMapPipeAtomicData *atmEnvData,
	float *envXform);
void CCustomCarEnvMapPipeline__SetupEnv(RpAtomic *atomic, RwFrame *envframe,
	RwMatrix *frminv, RwMatrix *envmat);
void CCustomCarEnvMapPipeline__SetupSpec(RpAtomic *atomic, RwMatrix *specmat,
	RwV3d *specdir);
void InstallCustomEnvMatDtorGuard(void);
ReflectionProfile ResolveReflectionProfile();
VehReflLegacyScalars vehResolveLegacyReflScalars(void);
