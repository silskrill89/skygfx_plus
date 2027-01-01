// vehicle_glass.cpp - glass/lens/light-mesh sampler state and lens
// diagnostics. Split from vehiclePipe.cpp (pure move); role contract
// in vehicle_glass.h.
#include "vehicle_glass.h"
#include "diagnostics.h"
#include "brdfLibrary.h"	// strstri / SURFACE_CAR_* (surface bridge verdicts)
#include "vehicle_specular.h"	// vehMaterialTexMissing
// Paint-name veto shared with VehShaders_IsGlassTexture: #emap*/remap*/*92body*
// paint bodies are never glass at any alpha. One predicate, two sites (the
// declaration lives in skygfx.h next to VehShaders_IsGlassTexture), so the
// classifier and the ghost guard can never disagree about a paint body.
extern RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);	// pipelinecommon.cpp
extern bool IsVehicleCopByID(int modelID);	// vehicles.cpp (same decl as veh_shaders.cpp) - policy now lives in veh_shaders.cpp
extern void *Rubber_Vehicle_Modern;	// pipeline_shaders.cpp - the PS the rubber draw binds (vehiclePipe.cpp)
// ---- moved body (verbatim from vehiclePipe.cpp) ----

// legacyFaithful master switch (docs/reports/legacy-faithful-plan.md §2.5):
// reads the effective config only; legacyFaithful=0 makes every gate a no-op.
bool vehLegacyFaithful(void)
{
	return config != NULL && config->legacyFaithful != 0;
}

// TEXTUREADDRESS leak plug: hand back the cb-entry addressing. L1 = rw cache;
// there is NO D3DRS counterpart (L2 N/A), so L3 = per-stage device sampler
// addressing for the stages the FX passes sample (0 diffuse, 1 env, 2 spec).
// Idempotent for callers that never pushed WRAP.
void vehiclePipe_restoreTextureAddress(const VehicleRenderState *state)
{
	// legacyFaithful (V15): skip the sampler-addressing restore; the
	// PS2-ref never restored rwTEXTUREADDRESSWRAP, so leave addressing as the
	// caller/PS2 path leaves it. Default (legacyFaithful=0) is unchanged.
	if(vehLegacyFaithful())
		return;
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)state->textureaddress);
	if(d3d9device){
		for(int i = 0; i < 3; i++){
			d3d9device->SetSamplerState(i, D3DSAMP_ADDRESSU, state->sampU[i]);
			d3d9device->SetSamplerState(i, D3DSAMP_ADDRESSV, state->sampV[i]);
		}
	}
}

// ---------------------------------------------------------------------------
// Light-sprite state probe - throttled, one line per 2 s.
//
// The headlight/taillight lens meshes are the vehicle pipe's light sprites
// (the corona analogue): a soft-edged quad whose look depends on the additive
// blend block and the alpha test. Reads ALL THREE layers (rw cache / RW driver
// cache / raw device) plus the stage-0 texture ops, so one live session can
// tell a real leak (layers disagree and stay disagreeing) from the normal
// one-draw device lag (device behind pending, repaired by the next flush).
// ---------------------------------------------------------------------------
void
vehiclePipe_logLightState(RpMaterial *material, bool isHeadlight, bool isTaillight,
                          int hasAlpha, void *ps)
{
	if(!dbglog_throttle("light_sprite"))
		return;

	RwUInt32 rwZ = 0, rwVtx = 0, rwSrc = 0, rwDst = 0, rwFn = 0, rwRef = 0;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZ);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwVtx);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &rwFn);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &rwRef);

	RwUInt32 drvZ = 0, drvVtx = 0, drvSrc = 0, drvDst = 0, drvFn = 0, drvRef = 0, drvOp = 0;
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &drvZ);
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &drvVtx);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &drvSrc);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &drvDst);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &drvFn);
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &drvRef);
	RwD3D9GetRenderState(D3DRS_BLENDOP, &drvOp);

	DWORD devZ = 0, devVtx = 0, devSrc = 0, devDst = 0, devFn = 0, devRef = 0, devOp = 0;
	DWORD s0c = 0, s0a = 0, s0ca1 = 0, s0aa1 = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZ);
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devVtx);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &devFn);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &devRef);
		d3d9device->GetRenderState(D3DRS_BLENDOP, &devOp);
		d3d9device->GetTextureStageState(0, D3DTSS_COLOROP, &s0c);
		d3d9device->GetTextureStageState(0, D3DTSS_COLORARG1, &s0ca1);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAOP, &s0a);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG1, &s0aa1);
	}

	dbglog("[LightSprite] tex='%s' head=%d tail=%d hasAlpha=%d ps=%p | "
	       "rw(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u) "
	       "drv(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u op=%u) "
	       "dev(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u op=%u) "
	       "s0(colorop=%u carg1=%u alphaop=%u aarg1=%u)",
	       (material && material->texture && material->texture->name) ? material->texture->name : "",
	       isHeadlight ? 1 : 0, isTaillight ? 1 : 0, hasAlpha, ps,
	       (unsigned)rwZ, (unsigned)rwVtx, (unsigned)rwSrc, (unsigned)rwDst,
	       (unsigned)rwFn, (unsigned)rwRef,
	       (unsigned)drvZ, (unsigned)drvVtx, (unsigned)drvSrc, (unsigned)drvDst,
	       (unsigned)drvFn, (unsigned)drvRef, (unsigned)drvOp,
	       (unsigned)devZ, (unsigned)devVtx, (unsigned)devSrc, (unsigned)devDst,
	       (unsigned)devFn, (unsigned)devRef, (unsigned)devOp,
	       (unsigned)s0c, (unsigned)s0ca1, (unsigned)s0a, (unsigned)s0aa1);
}

void vehSamplerGet(int stage, VehSamplerState *s)
{
	// D3D9 defaults, pre-seeded so a failed Get never makes the caller log or
	// hand back garbage (same idiom as buildingPipe_saveRenderState).
	s->min = s->mag = s->mip = D3DTEXF_POINT;
	s->addrU = s->addrV = D3DTADDRESS_WRAP;
	s->valid = false;
	if(!d3d9device)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	s->valid =
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_MINFILTER, &s->min)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_MAGFILTER, &s->mag)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_MIPFILTER, &s->mip)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_ADDRESSU, &s->addrU)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_ADDRESSV, &s->addrV));
}

void vehSamplerSet(int stage, const VehSamplerState *s)
{
	if(!d3d9device || !s->valid)
		return;
	d3d9device->SetSamplerState(stage, D3DSAMP_ADDRESSU, s->addrU);
	d3d9device->SetSamplerState(stage, D3DSAMP_ADDRESSV, s->addrV);
	d3d9device->SetSamplerState(stage, D3DSAMP_MINFILTER, s->min);
	d3d9device->SetSamplerState(stage, D3DSAMP_MAGFILTER, s->mag);
	d3d9device->SetSamplerState(stage, D3DSAMP_MIPFILTER, s->mip);
}

// Env/IBL sampler guard for the PBR paths (s1 = env map, s3 = IBL probe). The
// IBL probe is a tiny buffer (~480x270) sampled across the whole screen, and
// the s1 env map can be a small raster too, so a POINT filter at the bind
// snaps every screen pixel to a block (the translucent block-grid overlay)
// and a WRAP address folds the probe edges. MIPFILTER is the member no site
// ever sets: MIN/MAG alone do NOT smooth a mipmapped source - the mip level
// is still picked with POINT and changes in whole-texel steps. Read the live
// state first and write only the members that differ; when anything was
// written, print one throttled `[IblSamp]` receipt with the tuple that was
// there. Returns true when it wrote. Callers: the three s3 IBL binds
// (clampAddr), the two s1 env binds and the s2 mask bind (addressing stays the
// asset's) in the EnvPBR cb.
bool vehForceEnvSampler(IDirect3DDevice9 *dev, DWORD stage, bool clampAddr)
{
	if(!dev) return false;
	VehSamplerState was;
	vehSamplerGet((int)stage, &was);
	const DWORD wantU = clampAddr ? D3DTADDRESS_CLAMP : was.addrU;
	const DWORD wantV = clampAddr ? D3DTADDRESS_CLAMP : was.addrV;
	bool wrote = false;
	if(was.min != D3DTEXF_LINEAR){ dev->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); wrote = true; }
	if(was.mag != D3DTEXF_LINEAR){ dev->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); wrote = true; }
	if(was.mip != D3DTEXF_LINEAR){ dev->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR); wrote = true; }
	if(was.addrU != wantU){ dev->SetSamplerState(stage, D3DSAMP_ADDRESSU, wantU); wrote = true; }
	if(was.addrV != wantV){ dev->SetSamplerState(stage, D3DSAMP_ADDRESSV, wantV); wrote = true; }
	if(wrote && dbglog_throttle("IblSamp"))
		dbglog("[IblSamp] s%d min=%d mag=%d mip=%d addr=%d/%d (was min=%d mag=%d mip=%d addr=%d/%d)",
		       (int)stage, (int)D3DTEXF_LINEAR, (int)D3DTEXF_LINEAR, (int)D3DTEXF_LINEAR,
		       (int)wantU, (int)wantV,
		       (int)was.min, (int)was.mag, (int)was.mip, (int)was.addrU, (int)was.addrV);
	return wrote;
}

// ---------------------------------------------------------------------------
// Per-model lens/glass policy consumer - veh_shaders.cpp's LensPolicy table
// decides whether a model's lenses and windows may read blacked-out.
//
// The cruiser-vs-taxi difference this replaces: both cars are lit by the same
// era lens tint and the same c23 light params, but VehShaders_GetGlassTint()
// keys the GLASS tint on IsVehicleCopByID(): the cruiser (596/597/598) gets
// glassCop {0.06,0.07,0.10, strength 0.50} while the taxi (420/438) gets
// glassTaxi {0.35,0.28,0.15, 0.30}. That dark, high-strength cop preset is the
// blackout, and it was applied to EVERY marked cruiser.
//
// Policy: BLACKOUT is opt-in for the documented dark-lens models only; CLEAR
// is the default for everything else, so a marked cruiser and a taxi resolve
// to the same see-through policy.
//
// Matching is by model id: it is the only model identity the render callback
// has (VehShaders_GetModelIndex). The name column is documentation and the
// receipt label.
//
// OWNERSHIP: veh_shaders.cpp's LensPolicy table is the ONE owner (model table
// + [LensPolicy] receipt). This file only queries it - a second table here
// would re-apply the policy on top of what VehShaders_GetGlassTint() already
// applied, which double-darkened cruisers and contradicted the blackout fleet.
// ---------------------------------------------------------------------------
extern int VehShaders_GetLensPolicy(int modelID);
extern const char *VehShaders_GetLensPolicyName(int modelID);

// 0 = clear, 1 = blacked out. Thin pass-through, never a second policy copy.
int vehLensPolicyForModel(int modelID)
{
	return VehShaders_GetLensPolicy(modelID);
}

const char *vehLensPolicyName(int modelID)
{
	return VehShaders_GetLensPolicyName(modelID);
}

// c22/c23 for the GLASS path. LensPolicy (veh_shaders.cpp) is the single
// owner and VehShaders_GetGlassTint() already applied it (class tints for
// non-cops, the policy interpolation for cops and listed models), so this is
// a thin pass-through. Re-applying the policy here double-darkened cruisers
// and contradicted the blackout fleet.
void vehLensGlassTint(int modelID, float *r, float *g, float *b, float *strength)
{
	VehShaders_GetGlassTint(modelID, r, g, b, strength);
}

// TOD night factor for the light boost (docs/reports/final-fixes-approval.md
// §3a): 1 = full night, 0 = day. Same source as the glass c28 upload —
// CTimeCycle__m_CurrentColours.skyTop, the skyTop the engine has already
// interpolated (vehiclePipe.cpp:3380-3382) — and the same law the glass
// shader uses for nightDim (saturate(Luma(skyTop) * 1.8), Glass_Vehicle.hlsl).
// The 1/1.8 = 0.556 luma crossover is deliberate: every daytime sky
// (day skyTop ~0.59 luma) resolves to nightK = 0, so the boosts below stay
// byte-identical to the pre-TOD values in daylight. Single owner: the
// receiver in vehiclePipe.cpp ([VehLightTod]) calls this too, so receipt and
// upload can never disagree.
float vehLightNightK(void)
{
	const CColourSet &cs = CTimeCycle__m_CurrentColours;
	const float skyLuma = (0.299f * (float)cs.skyTopR +
	                       0.587f * (float)cs.skyTopG +
	                       0.114f * (float)cs.skyTopB) / 255.0f;
	float k = 1.0f - skyLuma * 1.8f;
	if(k < 0.0f) k = 0.0f;
	if(k > 1.0f) k = 1.0f;
	return k;
}

// c22/c23 for the LIGHT path: the getters already fold in LensPolicy
// (veh_shaders.cpp owns the tint), so this only budgets the light boost. A
// blacked-out lens is not a glowing lamp: the policy query dims the boost,
// but the tint is never re-applied here.
//
// TOD lift (§3a): night lenses were reading dead because the boost is
// constant across the clock while the sky-side lighting is not. The boost now
// follows the night factor — tail 1.5 -> 2.025, head 1.2 -> 1.5 at full
// night — which is a uniform lift for every model (the uniformity half of the
// fix: no per-era split, day byte-identical at nightK = 0).
void vehLensLightTint(int modelID, bool isTaillight, float *r, float *g, float *b,
	float *lightBoost)
{
	if(isTaillight)
		VehShaders_GetTaillightTint(modelID, r, g, b);
	else
		VehShaders_GetHeadlightTint(modelID, r, g, b);
	const float nightK = vehLightNightK();
	*lightBoost = isTaillight ? 1.5f * (1.0f + 0.35f * nightK)
	                          : 1.2f * (1.0f + 0.25f * nightK);
	if(vehLensPolicyForModel(modelID) == 1)
		*lightBoost = 0.10f;	// stealth/FBI lens: dim, not a lamp
}

// One throttled receipt per 2 s window: model, tex, TAC, alpha, policy.
void vehLensPolicyReceipt(int modelID, const char *texName, int tac, int alpha)
{
	if(!dbglog_throttle("LensPolicy"))
		return;
	dbglog("[LensPolicy] model=%d name='%s' tex='%s' TAC=%s alpha=%d policy=%s",
	       modelID, vehLensPolicyName(modelID), texName ? texName : "",
	       vehAlphaClassName(tac), alpha,
	       vehLensPolicyForModel(modelID) == 1 ? "blackout" : "clear");
}

// ---------------------------------------------------------------------------
// [TrimBlue] bounded receipt - window/trim/arch/chrome meshes.
//
// Evidence it serves: a cruiser's window frames and wheel-arch chrome read
// light blue while the same-family parts on a taxi look right. One line
// separates the two candidate causes:
//   * MISCLASSIFIED GLASS - the ordered name table claims the mesh as
//     SURFACE_CAR_GLASS (window/glass rows sit above trim; "trim" is shadowed
//     by "rim" -> CAR_WHEEL), so Glass_Vehicle draws hardware with glass
//     params. `path` is the final verdict after every guard in vehClassifyMesh.
//   * SKY-ONLY REFLECTION - c28 skyParams is filled even when s1 env and s3
//     IBL are unbound; SampleVehicleReflection() then returns the sky tint as
//     the whole reflection and Fresnel replaces the base with it at grazing.
// The PS fields are read back from the DEVICE after the draw, i.e. the final
// constants this draw used (c1 fxParams, c22 tint/opacity, c23 light/glass
// params, c28 sky) plus the bound s1/s3 textures.
//
// vehClassifyMesh() stashes the mesh identity; vehGlassHandBack() - the last
// call of the glass branch - prints it. Opaque meshes never reach the
// hand-back; their existing [VehPaint]/[VehBlack] receipts cover them.
// Bounded twice: at most 8 matching draws per frame, and the budget re-arms
// only when the "TrimBlue" 2 s throttle fires on a new frame.
// ---------------------------------------------------------------------------
struct TrimBlueMesh {
	const char *texName;
	int surfType;
	RwRGBA matCol;
	int path;
	bool valid;
};
static TrimBlueMesh trimBlueMesh;

static bool
trimBlueName(const char *n)
{
	if(!n || !n[0]) return false;
	return strstri(n, "window") || strstri(n, "trim") || strstri(n, "arch") ||
	       strstri(n, "chrome") || strstri(n, "pillar") || strstri(n, "molding");
}

static const char *
trimBlueSurfName(int surf)
{
	switch(surf){
	case SURFACE_CAR_BODY:      return "body";
	case SURFACE_CAR_CHROME:    return "chrome";
	case SURFACE_CAR_PLASTIC:   return "plastic";
	case SURFACE_CAR_RUBBER:    return "rubber";
	case SURFACE_CAR_GLASS:     return "glass";
	case SURFACE_CAR_TIRE:      return "tire";
	case SURFACE_CAR_WHEEL:     return "wheel";
	case SURFACE_CAR_HEADLIGHT: return "headlight";
	case SURFACE_CAR_TAILLIGHT: return "taillight";
	case SURFACE_CAR_CARBON:    return "carbon";
	case SURFACE_CAR_LEATHER:   return "leather";
	case SURFACE_CAR_FABRIC:    return "fabric";
	case SURFACE_CAR_DIRT:      return "dirt";
	case SURFACE_CAR_RUST:      return "rust";
	case SURFACE_CAR_MATTE:     return "matte";
	case SURFACE_CAR_CLEARCOAT: return "clearcoat";
	default:                    return "default";
	}
}

// SEH-fenced "is a texture bound on this stage?" probe for the receipts.
// GetTexture AddRefs its result; a driver fault in the query (or a stale
// device after a swap) must not strand that reference or take the receipt
// down with it, so the AddRef is released after the fence on every path
// (success, HRESULT failure, swallowed fault). Same pattern as the
// env-capture / pipeline-ibl receipt hardening.
static int
vehGlassStageBound(int stage)
{
	int bound = 0;
	IDirect3DBaseTexture9 *tex = NULL;
	if(!d3d9device || stage < 0)
		return 0;
	__try {
		if(SUCCEEDED(d3d9device->GetTexture((DWORD)stage, &tex)) && tex != NULL)
			bound = 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(dbglog_throttle("GlassReceiptFault"))
			dbglog("[Glass] GetTexture(stage=%d) fault during receipt probe", stage);
	}
	if(tex)
		tex->Release();
	return bound;
}

// Print the stashed mesh with the device's final PS state. Called from the
// hand-back, before the render-state restore (which never touches constants).
static void
trimBlueReceipt(void)
{
	if(!trimBlueMesh.valid)
		return;
	trimBlueMesh.valid = false;

	static unsigned int s_frame = 0xFFFFFFFFu;
	static int s_draw = 0;
	static bool s_arm = false;
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame != s_frame){
		s_frame = frame;
		s_draw = 0;
		s_arm = dbglog_throttle("TrimBlue");
	}
	if(!s_arm || s_draw >= 8)
		return;
	const int draw = s_draw++;

	float c1[4] = {0,0,0,0}, c22[4] = {0,0,0,0};
	float c23[4] = {0,0,0,0}, c28[4] = {0,0,0,0};
	int s1Bound = 0, s3Bound = 0;
	if(d3d9device){
		d3d9device->GetPixelShaderConstantF(1, c1, 1);
		d3d9device->GetPixelShaderConstantF(22, c22, 1);
		d3d9device->GetPixelShaderConstantF(23, c23, 1);
		d3d9device->GetPixelShaderConstantF(28, c28, 1);
		s1Bound = vehGlassStageBound(1);
		s3Bound = vehGlassStageBound(3);
	}

	dbglog("[TrimBlue] frame=%u draw=%d tex='%s' surf=%d(%s) path=%s matCol=(%u,%u,%u,%u) "
	       "tint=(%.2f,%.2f,%.2f,%.2f) sky=(%.2f,%.2f,%.2f str=%.2f) s1=%d s3=%d "
	       "PS c1=(%.2f,%.2f,%.2f,%.2f) c22=(%.2f,%.2f,%.2f,%.2f) "
	       "c23=(%.2f,%.2f,%.2f,%.2f) c28=(%.2f,%.2f,%.2f,%.2f)",
	       frame, draw, trimBlueMesh.texName ? trimBlueMesh.texName : "",
	       trimBlueMesh.surfType, trimBlueSurfName(trimBlueMesh.surfType),
	       trimBlueMesh.path == VEHMESH_GLASS ? "glass" :
	       (trimBlueMesh.path == VEHMESH_LIGHT ? "light" : "opaque"),
	       (unsigned)trimBlueMesh.matCol.red, (unsigned)trimBlueMesh.matCol.green,
	       (unsigned)trimBlueMesh.matCol.blue, (unsigned)trimBlueMesh.matCol.alpha,
	       c22[0], c22[1], c22[2], c22[3],
	       c28[0], c28[1], c28[2], c28[3], s1Bound, s3Bound,
	       c1[0], c1[1], c1[2], c1[3],
	       c22[0], c22[1], c22[2], c22[3],
	       c23[0], c23[1], c23[2], c23[3],
	       c28[0], c28[1], c28[2], c28[3]);
}

// ---------------------------------------------------------------------------
// [TaxiGlass] bounded receipt - taxi (model 420) only.
//
// The existing lines cannot tell the taxi's window mesh from its lens mesh:
// [LensPolicy] prints model/tex/TAC/alpha/policy only, [VehGlass2] prints the
// path and the device blend but no PS constants, and [TrimBlue] only fires for
// trim-named textures - the window's texture is 'vehiclegeneric256' and the
// lens' is 'vehiclelights128', so neither ever matches it. One receipt, two
// stages, model 420 only:
//   stage=class - the classification decision (surf, path, ghost demotion,
//                 material/vertex alpha, TAC, lens policy).
//   stage=final - the PS constants/bindings the glass or light draw used,
//                 read back from the device (c22 tint/opacity, c23 params,
//                 c28 sky, s1/s2 bound). Blend factors stay [VehGlass2]'s.
// Bounded: 2 s throttle, at most 6 lines per window, and both stages pair
// (the final only prints for a class line that printed).
// ---------------------------------------------------------------------------
struct TaxiGlassMesh {
	const char *texName;
	int surfType;
	int path;
	bool valid;
};
static TaxiGlassMesh taxiGlassMesh;

static bool
taxiGlassBudget(void)
{
	static unsigned int s_frame = 0xFFFFFFFFu;
	static int s_lines = 0;
	static bool s_arm = false;
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame != s_frame){
		s_frame = frame;
		s_lines = 0;
		s_arm = dbglog_throttle("TaxiGlass");
	}
	if(!s_arm || s_lines >= 6)
		return false;
	s_lines++;
	return true;
}

static const char *
taxiPathName(int path)
{
	return path == VEHMESH_GLASS ? "glass" : (path == VEHMESH_LIGHT ? "light" : "opaque");
}

// ---------------------------------------------------------------------------
// [VehGlassRoute] bounded receipt - the first 16 classifier hits of the run.
// One line per mesh decision: matA, modelClass (cop/taxi/fbi/swat/other),
// verdict (glass/opaque/lens) and the deciding rule. Bounded statically at 16
// lines for the whole process, so it can never flood the log.
// ---------------------------------------------------------------------------
static const char *
vehRouteModelClass(int modelID)
{
	// Same model families the lens policy table names (veh_shaders.cpp):
	// stealth/FBI/SWAT before cops because 490/528 also answer IsVehicleCopByID.
	if(modelID == 490 || modelID == 528) return "fbi";
	if(modelID == 601)                    return "swat";
	if(modelID == 420 || modelID == 438) return "taxi";
	if(modelID == 596 || modelID == 597 || modelID == 598 || modelID == 599 ||
	   modelID == 427)                    return "cop";
	return "other";
}

static const char *
vehRouteVerdictName(int path)
{
	return path == VEHMESH_GLASS ? "glass" : (path == VEHMESH_LIGHT ? "lens" : "opaque");
}

// ---------------------------------------------------------------------------
// Light side from the lens geometry (shared vehiclelights128 atlas split).
//
// vehiclelights128 / vehiclelightson128 are one 2048x2048 atlas shared by
// headlights, taillights and indicators; on stock DFFs the lens materials are
// sub-meshes of the "chassis" atomic (there is no per-lamp atomic; the
// headlights/taillights frames are childless dummies). The game's light
// pre-pass (0x4c8220) also normalises their marker RGB to white before the
// custom pipe callback runs, so neither the texture name, the node name, nor
// material->color can split front from rear: every such mesh fell through to
// the headlight tint/boost (receipts: head=1 tail=0 on the whole run).
//
// The mesh vertices still carry the truth: SA vehicle model space puts the
// front at +Y (headlights dummy +Y, taillights -Y on stock models). Compute
// the material's vertex centroid in root-frame space and use its Y sign.
// Cached per (material, geometry): the model is static, and the cache keeps
// the cost O(1) per draw after the first frame.
// ---------------------------------------------------------------------------
struct VehLightSideCacheEntry {
	const RpMaterial *material;
	const RpGeometry *geometry;
	signed char side;	// +1 front (head), -1 rear (tail), 0 unknown
};
enum { VEH_LIGHT_SIDE_CACHE_SIZE = 128 };
static VehLightSideCacheEntry s_vehLightSideCache[VEH_LIGHT_SIDE_CACHE_SIZE];

static signed char
vehLightSideFromGeometry(RpAtomic *atomic, const RpMaterial *material)
{
	if(!atomic || !material)
		return 0;
	RpGeometry *geo = atomic->geometry;
	if(!geo || !geo->mesh || !geo->morphTarget || geo->numVertices <= 0)
		return 0;
	const unsigned hash =
		(((unsigned)(size_t)material >> 4) ^
		 (((unsigned)(size_t)geo >> 4) * 2654435761u)) &
		(unsigned)(VEH_LIGHT_SIDE_CACHE_SIZE - 1);
	VehLightSideCacheEntry &ce = s_vehLightSideCache[hash];
	if(ce.material == material && ce.geometry == geo)
		return ce.side;
	const RwV3d *verts = geo->morphTarget[0].verts;
	if(!verts)
		return 0;
	const RpMeshHeader *mh = geo->mesh;
	if(mh->numMeshes == 0)
		return 0;
	// The mesh array follows the header (+ optional firstMeshOffset); meshes
	// with the same material are summed so split primitive groups still
	// resolve to one lens centroid.
	const RpMesh *meshes = (const RpMesh*)((const RwUInt8*)mh +
		sizeof(RpMeshHeader) + mh->firstMeshOffset);
	double sx = 0.0, sy = 0.0, sz = 0.0;
	unsigned long count = 0;
	for(RwUInt32 mi = 0; mi < (RwUInt32)mh->numMeshes; ++mi){
		const RpMesh &m = meshes[mi];
		if(m.material != material || !m.indices)
			continue;
		for(RwUInt32 k = 0; k < m.numIndices; ++k){
			const RwUInt32 vi = (RwUInt32)m.indices[k];
			if(vi >= (RwUInt32)geo->numVertices)
				continue;
			sx += verts[vi].x;
			sy += verts[vi].y;
			sz += verts[vi].z;
			++count;
		}
	}
	if(count == 0)
		return 0;
	RwFrame *frame = RpAtomicGetFrame(atomic);
	if(!frame)
		return 0;
	RwFrame *root = frame;
	for(int i = 0; i < 128; ++i){
		RwFrame *parent = RwFrameGetParent(root);
		if(!parent || parent == root)
			break;
		root = parent;
	}
	RwMatrix *atomicLtm = RwFrameGetLTM(frame);
	RwMatrix *rootLtm = RwFrameGetLTM(root);
	if(!atomicLtm || !rootLtm)
		return 0;
	RwV3d geomCentroid = {
		(RwReal)(sx / (double)count),
		(RwReal)(sy / (double)count),
		(RwReal)(sz / (double)count)
	};
	RwV3d worldCentroid, rootCentroid;
	RwV3dTransformPoint(&worldCentroid, &geomCentroid, atomicLtm);
	RwMatrix rootInv;
	if(RwMatrixInvert(&rootInv, rootLtm) == NULL)
		return 0;
	RwV3dTransformPoint(&rootCentroid, &worldCentroid, &rootInv);
	signed char side = 0;
	// Dead-center materials (e.g. an interior/dome lamp at Y ~ 0) keep the
	// legacy query order instead of being forced onto one side.
	if(rootCentroid.y > 0.10f)
		side = 1;
	else if(rootCentroid.y < -0.10f)
		side = -1;
	if(side != 0){
		ce.material = material;
		ce.geometry = geo;
		ce.side = side;
	}
	return side;
}

// Geometry side probe, exported for the [VehLightTod] receipt in
// vehiclePipe.cpp (same value the classifier stores as geoLightSide: +1 head,
// -1 tail, 0 unknown). The cache above is keyed on (material, geometry), so a
// repeat call inside the same draw is a hash hit - no extra vertex walk. The
// receipt needs it to count the geoLightSide == 0 cases: those are the lenses
// that fall through to the name/material-colour hint and are the
// lenscrack/misclass suspects (capture-first plan, final-fixes-approval §3a).
int vehLightSideProbe(RpAtomic *atomic, const RpMaterial *material)
{
	return (int)vehLightSideFromGeometry(atomic, material);
}

static void
vehGlassRouteReceipt(int modelIndex, int matA, int path, const char *reason,
                     const char *nodeName)
{
	enum { VEHGLASS_ROUTE_MAX = 16 };
	static int s_lines = 0;
	if(s_lines >= VEHGLASS_ROUTE_MAX)
		return;
	s_lines++;
	dbglog("[VehGlassRoute] class=%s model=%d matA=%d verdict=%s reason=%s node='%s'",
	       vehRouteModelClass(modelIndex), modelIndex, matA,
	       vehRouteVerdictName(path), reason ? reason : "?",
	       nodeName ? nodeName : "");
}

static void
taxiGlassClassReceipt(const char *texName, int surfType, int path, bool demoted,
                      int matA, int hasA, int vA, int tac, int modelIndex)
{
	if(modelIndex != 420 || !taxiGlassBudget())
		return;
	dbglog("[TaxiGlass] stage=class model=%d tex='%s' surf=%d(%s) path=%s demoted=%d "
	       "matA=%d hasA=%d vA=%d TAC=%s policy=%s",
	       modelIndex, texName ? texName : "", surfType, trimBlueSurfName(surfType),
	       taxiPathName(path), demoted ? 1 : 0, matA, hasA, vA,
	       vehAlphaClassName(tac), vehLensPolicyName(modelIndex));
	taxiGlassMesh.texName = texName;
	taxiGlassMesh.surfType = surfType;
	taxiGlassMesh.path = path;
	taxiGlassMesh.valid = true;
}

static void
taxiGlassFinalReceipt(void)
{
	if(!taxiGlassMesh.valid)
		return;
	const TaxiGlassMesh m = taxiGlassMesh;
	taxiGlassMesh.valid = false;
	if(!taxiGlassBudget())
		return;

	float c22[4] = {0,0,0,0}, c23[4] = {0,0,0,0}, c28[4] = {0,0,0,0};
	int s1Bound = 0, s3Bound = 0;
	if(d3d9device){
		d3d9device->GetPixelShaderConstantF(22, c22, 1);
		d3d9device->GetPixelShaderConstantF(23, c23, 1);
		d3d9device->GetPixelShaderConstantF(28, c28, 1);
		s1Bound = vehGlassStageBound(1);
		s3Bound = vehGlassStageBound(3);
	}
	dbglog("[TaxiGlass] stage=final tex='%s' surf=%d(%s) path=%s c22=(%.2f,%.2f,%.2f,%.2f) "
	       "c23=(%.2f,%.2f,%.2f,%.2f) sky=(%.2f,%.2f,%.2f str=%.2f) s1=%d s3=%d",
	       m.texName ? m.texName : "", m.surfType, trimBlueSurfName(m.surfType),
	       taxiPathName(m.path),
	       c22[0], c22[1], c22[2], c22[3],
	       c23[0], c23[1], c23[2], c23[3],
	       c28[0], c28[1], c28[2], c28[3], s1Bound, s3Bound);
}

// Reset the per-mesh receipt stashes on device reset / device swap: they hold
// material texture-name pointers that may be freed/recreated across a Reset.
// (The former CopTrim stash that also lived here was a dead duplicate: its
// only receipt had no caller anywhere - the live [CopTrim] receipt is
// vehiclePipe.cpp's vehCopTrimReceipt(texName, nodeName, ...) - so the keys,
// counter and receipt went with it; see docs/reports/fixA-vehicle-pipeline.md.)
void
vehGlassInvalidateCaches(void)
{
	trimBlueMesh.valid = false;
	taxiGlassMesh.valid = false;
}

// ---------------------------------------------------------------------------
// Cabin / interior surface predicate - ONE predicate, three consumers.
//
// ROOT CAUSE (docs/reports/vehicle-cabin-dark.md): SA cabin geometry carries
// the DFF bytes of a *window-like* material: a near-black material colour
// (runtime [VehBlack] copcarla92interior128 matCol=(0.00,0.00,0.00) base=0.003,
// vehicledash32 base=0.000) and a non-255 material alpha (0 / 16 / 32 / 48).
// The vehicle path consumed BOTH as signals:
//   * alpha < 200 -> VehShaders_IsGlassTexture's alpha fallback claimed cabin
//     textures (runtime [VehGlass2] frame=49364 tex='peren92interior128'
//     surf=160 glass=1 matA=32 opacity=0.13 -> [VehPBRConst] path=glass
//     c22=(0.100,0.220,0.300,0.125) = the WINDOW tint at 13 % opacity), and
//   * material alpha != 255 -> blend with shaderAlpha=0.00 (runtime
//     [VehGlass2] demoted-glass draw tex='vehicledash32' matA=0 TAC=FADED
//     blend=1 shaderAlpha=0.00) = a translucent dash over the dark cabin.
// Neither byte is a lighting or translucency signal for cabin geometry: a
// seat/dash/floor is solid and keeps its colour in the texture. So all three
// consumers share this name predicate (same pattern as vehNameIsPaintTexture
// / vehNameIsHardware):
//   1. vehicle_glass.cpp  vehClassifyMesh  - cabin is never glass (this file)
//   2. vehiclePipe.cpp    body alpha policy - cabin is solid (blend off, PS
//                                            alpha 1, cutout holes kept)
//   3. vehiclePipe.cpp    matCol upload     - near-black cabin tint lifted to
//                                            neutral white
// "window"/"windscreen" nodes and every real glass texture name (glassbake,
// vehiclegeneric256, vehicleshatter128) match none of the nouns below.
bool
vehNameIsCabin(const char *n)
{
	static const char *cabin[] = {
		"interior", "cabin", "dash", "seat", "carpet", "console",
		"upholst", "headrest", "armrest",
	};
	if(!n || !n[0])
		return false;
	for(size_t i = 0; i < sizeof(cabin)/sizeof(cabin[0]); i++)
		if(strstri(n, cabin[i]))
			return true;
	return false;
}

// [VehMissingTex] FLIP COUNTER (damaged-vehicle-yellow Phase 0,
// final-fixes-approval §3c). The root hypothesis is not "this material never
// had a texture" but "the raster comes and goes on the SAME RpMaterial"
// (game-side raw swap / TXD eviction UAF -> zeroed reuse = yellow, wrong-object
// reuse = purple, heap churn = frame flip). A one-shot miss line cannot show
// that: it only proves the material was missing at the instant it printed.
// So sample EVERY hit of the body/paint material set (not just the misses) and
// keep the previous hasTex/hasRaster per material pointer; a change is a flip.
//
// Bounded: fixed 32-entry table, no allocator work, no static destructor.
// Throttled: flips are counted always, the line prints through the global 2 s
// dbglog_throttle("VehMissingTexFlip") gate. Receipt only, no behaviour change.
struct VehMissingTexFlipEntry {
	const RpMaterial *mat;
	unsigned char hasTex;
	unsigned char hasRaster;
	unsigned flips;
};
enum { VEH_MISSINGTEX_FLIP_SIZE = 32 };
static VehMissingTexFlipEntry s_vehMissFlip[VEH_MISSINGTEX_FLIP_SIZE];
static int s_vehMissFlipCount = 0;

static void
vehMissingTexFlipSample(const RpMaterial *material, const char *texName,
                        int surfType, int modelIndex)
{
	if(!material)
		return;
	const unsigned char hasTex = (material->texture != NULL) ? 1 : 0;
	const unsigned char hasRaster =
		(material->texture && material->texture->raster) ? 1 : 0;
	VehMissingTexFlipEntry *e = NULL;
	for(int i = 0; i < s_vehMissFlipCount; i++){
		if(s_vehMissFlip[i].mat == material){
			e = &s_vehMissFlip[i];
			break;
		}
	}
	if(e == NULL){
		// First sighting: seed the baseline, never a flip.
		if(s_vehMissFlipCount >= VEH_MISSINGTEX_FLIP_SIZE)
			return;	// table full: no new keys, existing ones keep counting
		e = &s_vehMissFlip[s_vehMissFlipCount++];
		e->mat = material;
		e->hasTex = hasTex;
		e->hasRaster = hasRaster;
		e->flips = 0;
		return;
	}
	if(e->hasTex == hasTex && e->hasRaster == hasRaster)
		return;
	if(dbglog_throttle("VehMissingTexFlip"))
		dbglog("[VehMissingTexFlip] mat=%p tex='%s' surf=%d model=%d hasTex=%u->%u hasRaster=%u->%u flips=%u",
		       (const void*)material, texName ? texName : "", surfType, modelIndex,
		       (unsigned)e->hasTex, (unsigned)hasTex,
		       (unsigned)e->hasRaster, (unsigned)hasRaster, e->flips + 1u);
	e->hasTex = hasTex;
	e->hasRaster = hasRaster;
	e->flips++;
}

// ---------------------------------------------------------------------------
// Mesh classification - moved verbatim out of the EnvPBR callback.
// ---------------------------------------------------------------------------
VehMeshClass
vehClassifyMesh(RpMaterial *material, const char *texName, int surfType,
                bool hasAlpha, RwUInt32 vertexAlpha, int modelIndex,
                const char *nodeName, RpAtomic *atomic)
{
	VehMeshClass out;
	out.path = VEHMESH_OPAQUE;
	out.isHead = out.isTail = out.isTire = out.skip = out.glassDemoted = false;
	trimBlueMesh.valid = false;	// stash belongs to THIS mesh only
	taxiGlassMesh.valid = false;	// same: the final stage pairs with this mesh
	const char *routeReason = "opaque";
	// Null guards: the classifier dereferences material->color / texture
	// unconditionally; NULL material means "nothing to draw" (skip).
	if(!material){
		out.skip = true;	// the other flags were cleared above
		return out;
	}
	if(!texName)
		texName = "";

	const bool zeroAlpha = material->color.alpha == 0;
	// Paint veto (report §4-A): the same predicate VehShaders_IsGlassTexture
	// runs first (veh_shaders.cpp). Its primary job is inside the classifier;
	// repeating it here keeps the demote path consistent if the classifier is
	// ever reordered or bypassed, and names the [VehGlassRoute] receipt.
	const bool paintName = vehNameIsPaintTexture(texName);

	// Vanilla glass route (VehicleModelInfo.cpp:948-972): any atomic whose
	// node name starts "windscreen" (case-insensitive) goes to the alpha/
	// glass path even when material alpha is 255 - e.g. windscreen_dam
	// (vehicleshatter128) which the texture-name/alpha heuristics below would
	// otherwise classify opaque. The guards below still demote it (ghost
	// alpha 0/16, untextured), same as any other glass candidate.
	const bool windscreenNode = nodeName && _strnicmp(nodeName, "windscreen", 10) == 0;
	// Cabin predicate (see vehNameIsCabin above): a windscreen node is vanilla's
	// authoritative glass rule and always wins; every other cabin-named texture
	// is interior geometry, never glazing.
	const bool cabinMesh = !windscreenNode && vehNameIsCabin(texName);
	bool isGlassMesh = VehShaders_IsGlassTexture(texName, hasAlpha, material->color.alpha) ||
	                   windscreenNode;
	// Cabin veto (root-cause fix #1): the material-alpha fallback in
	// VehShaders_IsGlassTexture claimed cabin textures carrying SA's
	// intermediate alphas (peren92interior128 A32/A48) and drew them through
	// Glass_Vehicle: window tint (0.10,0.22,0.30) at 13-19 % opacity = a dark
	// panel instead of a lit one. Runs BEFORE the ghost guard so a cabin mesh
	// never picks up glassDemoted (which would re-enable the FADED blend arm).
	if(isGlassMesh && cabinMesh){
		routeReason = "cabin-opaque";
		isGlassMesh = false;
		if(dbglog_throttle("VehInteriorRoute"))
			dbglog("[VehInterior] glass route vetoed: cabin tex='%s' surf=%d matA=%d hasA=%d model=%d node='%s'",
			       texName, surfType, material->color.alpha, hasAlpha ? 1 : 0,
			       modelIndex, nodeName ? nodeName : "");
	}
	// Ghost-car guard: IsGlassTexture's alpha<200 fallback also fires for
	// body panels whose material alpha is <200. Positive window/glass name
	// matches classify as SURFACE_CAR_GLASS, not BODY - so BODY + glass
	// means the fallback claimed a paint mesh: it then draws through
	// Glass_Vehicle with fresnel alpha 0.3-0.8 -> translucent white ghost.
	// Keep the fallback for empty/unknown names (modded glass with no
	// window/glass/windscreen substring) only.
	//
	// The guard only demotes materials that cannot carry real glass
	// translucency:
	//   * alpha 0  - no translucency of its own. Glass_Vehicle floors the
	//                opacity at 1/3, so it fabricates one -> the ghost.
	//   * alpha 16 - SA's paint marker (vehiclePipe.cpp matPaintMarker):
	//                "use the car paint colour", never a glass value.
	// A deliberate intermediate alpha is what the shipped window materials
	// actually carry: docs/reports/cop-vs-taxi.md's per-mesh table lists
	// A128 on windscreen_ok and every door window and A102 on the chassis of
	// BOTH the cruiser and the taxi. Those are the windows - demoting them
	// draws the panes opaque on the body path (no glass tint at all), which
	// is the taxi's "windows not tinted" report.
	//
	// [VehGlass2] discriminator: log the per-texture alpha class at the
	// moment of demotion, so one run decides between the two black-window
	// suspects: TAC=OPAQUE/CUTOUT means the demoted mesh entered the opaque
	// path where the TAC reconcile below forces blend off (OPAQUE also
	// forces PS alpha 1 -> an opaque pane); TAC=FADED means the opaque path
	// still blends and the black comes from the shader (Glass_Vehicle/VTX
	// colour), not from this guard.
	const bool ghostAlpha = material->color.alpha == 0 || material->color.alpha == 16 ||
	                        paintName;	// report §4-A: a paint body demotes at ANY alpha
	int demotedTac = TAC_UNKNOWN;	// its texture alpha class at demotion
	// Vanilla node rule: a "windscreen" node is routed to the alpha/glass path
	// unconditionally (VehicleModelInfo.cpp:948-972). The ghost guard must
	// not demote it to the opaque body path (that drew a tinted windscreen
	// pane opaque when its material alpha was 0/16 and its texture classed
	// TAC_OPAQUE); only a non-windscreen body panel can be the ghost.
	if(isGlassMesh && texName && texName[0] && !windscreenNode &&
	   surfType == SURFACE_CAR_BODY && ghostAlpha){
		// Paint bodies report the paint veto (the classifier's primary veto
		// already claimed them before the guard could run - this arm is the
		// defense-in-depth copy); plain ghost alphas keep "ghost-demote".
		routeReason = paintName ? "paint-alpha" : "ghost-demote";
		out.glassDemoted = true;
		if(config && config->texAlphaClassify && material->texture && material->texture->raster)
			demotedTac = vehClassifyTextureAlpha(material->texture);
		if(dbglog_throttle("VehGlass2Guard"))
			dbglog("[VehGlass2] BODY-named glass -> opaque path tex='%s' matA=%d hasA=%d vA=%d paintMarker=%d TAC=%s texHasAlpha=%d model=%d",
			       texName, material->color.alpha, hasAlpha ? 1 : 0,
			       vertexAlpha ? 1 : 0,
			       material->color.alpha == 16,
			       vehAlphaClassName(demotedTac),
			       (demotedTac == TAC_FADED || demotedTac == TAC_CUTOUT) ? 1 : 0,
			       modelIndex);
		isGlassMesh = false;
	}
	// Untextured mesh: the alpha fallback above has no texture alpha to read
	// (hasAlpha comes from vertex/material alpha only), so it is NOT glass
	// evidence. Glass_Vehicle would sample the white fallback texture for it
	// and composite env/tint over that -> the mint-white untextured frame.
	// A positive glass-name match needs a texture anyway, so nothing real is
	// lost by routing it to the opaque path.
	if(isGlassMesh && vehMaterialTexMissing(material)){
		routeReason = "untextured";
		if(dbglog_throttle("VehGlass2Guard"))
			dbglog("[VehGlass2] untextured glass -> opaque path matA=%d hasA=%d",
			       material->color.alpha, hasAlpha ? 1 : 0);
		isGlassMesh = false;
	}
	// [VehMissingTex] diagnosis (damaged-vehicle-yellow): a body/paint material
	// whose texture is missing (NULL texture or NULL raster) binds gpWhiteTexture
	// and keeps the carcols paint colour => flat saturated paint-coloured blob
	// with no texture detail (yellow for taxis). Common trigger: damage/remap
	// state leaves a paint-marker or #emap/92body material with a lost raster.
	// Bounded (throttled); receipt only, no behaviour change.
	if(surfType == SURFACE_CAR_BODY || paintName || material->color.alpha == 16){
		// Phase 0 flip counter runs on the whole material set (hit AND miss) so
		// a present->missing->present cycle on one RpMaterial is visible; the
		// miss line below keeps its own format.
		vehMissingTexFlipSample(material, texName, surfType, modelIndex);
		if(vehMaterialTexMissing(material)){
			if(dbglog_throttle("VehMissingTexBody"))
				dbglog("[VehMissingTex] body texture missing tex='%s' surf=%d matA=%d paint=%d paintMarker=%d model=%d node='%s' hasTex=%d hasRaster=%d",
				       texName, surfType, (int)material->color.alpha, paintName ? 1 : 0,
				       (material->color.alpha == 16) ? 1 : 0, modelIndex, nodeName ? nodeName : "",
				       (material->texture != NULL) ? 1 : 0,
				       (material->texture && material->texture->raster) ? 1 : 0);
		}
	}
	// Tail/head split (parity delta #6): vehiclelights128 is one shared
	// texture, so a surface-type-only check forces HEADLIGHT and every lens
	// got the warm headlight tint. Prefer an explicit tail/rear/brake name or
	// a red-dominant material colour BEFORE falling back to the headlight
	// classification (ref :3715-3721).
	//
	// Light gate: that loose evidence may only DISAMBIGUATE a light, never
	// PROMOTE an arbitrary mesh into the lens shader. On its own, "tail"
	// also matches "detail" (dozer92detail128), "rear" matches window names,
	// and a red material colour only says the mesh carries red paint. The
	// 2026-12-18 runtime log proves the cost: vehiclegrunge256 and
	// vehiclegeneric256 - the car's paint/grunge textures, material colour =
	// the paint colour - were drawn through Glass_Vehicle as taillights
	// (head=0 tail=1) for every red car. A lens candidate must first be a
	// light: the surface bridge says head/tail, or the name carries a light
	// noun. Bare tail/rear names and material colour then choose the side
	// (ref precedence kept).
	//
	// "brake" is deliberately NOT a light noun (bike disc fix, @23@): the
	// bike brake DISC textures copbike92brakes64 / pcj60092brakes64 /
	// bf40092brakes64 / sanchez92brakes64 all carry that substring while the
	// surface bridge correctly says BODY (surf=160) - the lightName arm
	// promoted them to a lens candidate and tailName's "brake" picked the
	// TAIL side, so the light path drew the rotor additively with the red
	// taillight tint x1.5 boost (receipts: c22=(0.997,0.159,0.100,0.949)
	// c23=(1.000,1.500,0,0), blend src=5 dst=2, atest=ALWAYS) = the bright
	// orange/yellow disc glow through the wheel spokes (see
	// docs/reports/fixA-vehicle-pipeline.md "Bike disc brakes"). Real brake
	// lights contain "light" ("brakelight"/"brake_light" - also the
	// surface-bridge TAILLIGHT rows), so their route is unchanged; "brake"
	// stays in tailName below only to pick the tail SIDE for a mesh that is
	// already a light by another signal.
	// Side hints: light dummy frames (headlights/taillights) name the side on
	// modded models, but stock SA lens meshes live on "chassis" and the
	// game's light pre-pass whitens material->color, so geometry is the
	// authoritative split for the shared vehiclelights128 atlas.
	const char *nodeStr = nodeName ? nodeName : "";
	const bool nodeLightNoun = strstri(nodeStr, "light") ||
		strstri(nodeStr, "lamp") || strstri(nodeStr, "lens");
	const bool nodeTail = nodeLightNoun &&
		(strstri(nodeStr, "tail") || strstri(nodeStr, "rear") ||
		 strstri(nodeStr, "brake") || strstri(nodeStr, "back"));
	const bool nodeHead = nodeLightNoun && !nodeTail &&
		(strstri(nodeStr, "head") || strstri(nodeStr, "front"));
	bool lightName = texName && (strstri(texName, "light") ||
		strstri(texName, "lamp") || strstri(texName, "lens"));
	bool lightTex = surfType == SURFACE_CAR_HEADLIGHT || surfType == SURFACE_CAR_TAILLIGHT ||
		lightName || nodeTail || nodeHead;
	bool tailName = texName && (strstri(texName, "tail") || strstri(texName, "rear") ||
		strstri(texName, "brake"));
	bool matRed = material->color.red > (material->color.green + 24) &&
		material->color.red > (material->color.blue + 24);
	const signed char geoLightSide = lightTex
		? vehLightSideFromGeometry(atomic, material) : 0;
	bool isTaillight = !isGlassMesh && lightTex &&
		(nodeTail || tailName || surfType == SURFACE_CAR_TAILLIGHT ||
		 geoLightSide < 0 ||
		 (!nodeHead && geoLightSide == 0 && matRed));
	bool isHeadlight = !isGlassMesh && !isTaillight && lightTex &&
		(nodeHead || geoLightSide > 0 ||
		 surfType == SURFACE_CAR_HEADLIGHT || lightName);
	bool isLightMesh = isHeadlight || isTaillight;
	// Gate on the handle the rubber draw actually binds (vehiclePipe.cpp:
	// vehDedupePS(&vehDedupe, Rubber_Vehicle_Modern, "rubber_ps")). The legacy
	// Rubber_Vehicle handle is still created (pipeline_shaders.cpp) but no draw
	// binds it - the old gate classified tires only when a shader that is never
	// used existed, so with the Modern handle NULL the tire path silently fell
	// through to the opaque path.
	bool isTireMesh  = !isGlassMesh && !isLightMesh && Rubber_Vehicle_Modern && surfType == SURFACE_CAR_TIRE;

	out.path = isGlassMesh ? VEHMESH_GLASS : (isLightMesh ? VEHMESH_LIGHT : VEHMESH_OPAQUE);
	out.isHead = isHeadlight;
	out.isTail = isTaillight;
	out.isTire = isTireMesh;
	// Vanilla never drops a mesh for material alpha 0 (HasAlphaMaterialCB
	// routes it to the alpha callback, CustomCarEnvMapPipeline.cpp:433 draws
	// every mesh). A body paint panel whose alpha byte is 0 must reach the
	// body-alpha decision (vehiclePipe.cpp TAC/translucent policy), not
	// vanish - skip only zero-alpha meshes on the non-body surface classes.
	// Cabin meshes are excluded from the skip: the glass router used to draw
	// them, so a cabin texture with material alpha 0 on a non-BODY surface
	// would otherwise vanish now that the cabin veto (above) sends it to the
	// opaque path.
	out.skip = zeroAlpha && !cabinMesh && !isGlassMesh && !isLightMesh &&
	           surfType != SURFACE_CAR_BODY && surfType != SURFACE_DEFAULT;
	if(isTaillight)
		routeReason = nodeTail ? "lens-tail-node" :
		              (tailName ? "lens-tail-name" :
		               (geoLightSide < 0 ? "lens-tail-geo" :
		                (surfType == SURFACE_CAR_TAILLIGHT ? "lens-tail-surf" : "lens-tail-red")));
	else if(isHeadlight)
		routeReason = nodeHead ? "lens-head-node" :
		              (geoLightSide > 0 ? "lens-head-geo" :
		               (surfType == SURFACE_CAR_HEADLIGHT ? "lens-head-surf" : "lens-head-name"));
	else if(isGlassMesh)
		routeReason = windscreenNode ? "glass-node" :
		              (surfType == SURFACE_CAR_GLASS ? "glass-name" : "glass-alpha");
	else if(paintName)
		// Paint body drawn on the opaque path BECAUSE of the veto - the
		// receipt that replaces the old "glass-alpha" claim on #emap/92body
		// bodies (report §4-A: expect reason=paint-alpha, envWeight=1.00).
		routeReason = "paint-alpha";
	else if(out.isTire)
		routeReason = "tire";
	else if(out.skip)
		routeReason = "zero-alpha";

	// [LensPolicy] one throttled receipt per window (model, tex, TAC, alpha,
	// policy) for the meshes the policy actually governs: glass, lens and the
	// ghost-guard-demoted glass. The TAC verdict is the same cached classifier
	// the guard uses, so this adds no per-texel work.
	if(isGlassMesh || isLightMesh || out.glassDemoted){
		int tac = TAC_UNKNOWN;
		if(material->texture && material->texture->raster)
			tac = vehClassifyTextureAlpha(material->texture);
		vehLensPolicyReceipt(modelIndex, texName, tac, (int)material->color.alpha);
		// [TaxiGlass] class stage; skipped meshes never reach the hand-back,
		// so they must not arm the final-stage stash.
		if(!out.skip)
			taxiGlassClassReceipt(texName, surfType, (int)out.path, out.glassDemoted,
			                      (int)material->color.alpha, hasAlpha ? 1 : 0,
			                      (int)vertexAlpha, tac, modelIndex);
	}

	// [TrimBlue] stash: the glass branch's hand-back reads the final PS state
	// back and prints one bounded line (see trimBlueReceipt).
	if(trimBlueName(texName)){
		trimBlueMesh.texName = texName;
		trimBlueMesh.surfType = surfType;
		trimBlueMesh.matCol = material->color;
		trimBlueMesh.path = (int)out.path;
		trimBlueMesh.valid = true;
	}
	vehGlassRouteReceipt(modelIndex, (int)material->color.alpha, (int)out.path,
	                     routeReason, nodeName);
	return out;
}

// ---------------------------------------------------------------------------
// Sampler plan - moved verbatim out of the EnvPBR callback.
// ---------------------------------------------------------------------------
VehGlassSamplerPlan
vehPlanGlassSamplers(bool isLight, bool spheremap, bool indoor)
{
	VehGlassSamplerPlan p;
	// s1 env map: this cb also runs while the reflection RT is being
	// rendered into (spheremap pass) - never bind the capture RT then.
	// s1 inherits sampler state (RW's SetTexture only pushes the raster):
	// the addressing stays the asset's.
	p.bindEnv = !spheremap;
	p.clampEnv = false;
	// s3 IBL probe: no sky/IBL at all for a lens, none during the spheremap
	// capture, none indoors (D3D9 samples an unbound stage as zero).
	p.bindIbl = !isLight && !spheremap && !indoor;
	p.clampIbl = true;
	// c28 skyParams is read unconditionally by Glass_Vehicle: a light gets
	// an explicit zero (never a stale sky); glass gets the timecycle sky only
	// when a reflection source is actually available. With s1 env and s3 IBL
	// both unbound, SampleVehicleReflection()'s only content IS the sky tint,
	// and Fresnel replaces the base with it at grazing angles - flat skyTop
	// blue on a window frame. No reflection source -> no sky term.
	extern IDirect3DTexture9 *g_iblTex;
	const bool envAvail = (p.bindEnv && reflectionTex != NULL) ||
	                      (p.bindIbl && g_iblTex != NULL);
	p.fillSky = !isLight && envAvail;
	return p;
}

// ---------------------------------------------------------------------------
// Address/blend hand-back - exact pre-draw snapshot restore.
// ---------------------------------------------------------------------------
void vehGlassAlphaSave(VehGlassAlphaState *s)
{
	// L1 rw cache
	s->rwVtxAlpha = s->rwSrc = s->rwDst = 0;
	s->rwAFunc = s->rwARef = s->rwAddr = 0;
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s->rwVtxAlpha);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &s->rwSrc);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &s->rwDst);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &s->rwAFunc);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &s->rwARef);
	RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS, &s->rwAddr);
	// L2 RW driver cache
	s->drvBlend = s->drvSrc = s->drvDst = s->drvOp = 0;
	s->drvATest = s->drvAFunc = s->drvARef = 0;
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &s->drvBlend);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &s->drvSrc);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &s->drvDst);
	RwD3D9GetRenderState(D3DRS_BLENDOP, &s->drvOp);
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &s->drvATest);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &s->drvAFunc);
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &s->drvARef);
	// L3 raw device (evidence: lets the receipt tell a coherent entry from a
	// drifted one; the restore target is the L2 authority).
	s->devBlend = s->devSrc = s->devDst = s->devOp = 0;
	s->devATest = s->devAFunc = s->devARef = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &s->devBlend);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &s->devSrc);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &s->devDst);
		d3d9device->GetRenderState(D3DRS_BLENDOP, &s->devOp);
		d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &s->devATest);
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &s->devAFunc);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &s->devARef);
	}
}

void vehGlassAlphaReadDevice(VehGlassDeviceBundle *b)
{
	b->blend = b->src = b->dst = b->op = 0;
	b->atest = b->afunc = b->aref = 0;
	if(!d3d9device)
		return;
	d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &b->blend);
	d3d9device->GetRenderState(D3DRS_SRCBLEND, &b->src);
	d3d9device->GetRenderState(D3DRS_DESTBLEND, &b->dst);
	d3d9device->GetRenderState(D3DRS_BLENDOP, &b->op);
	d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &b->atest);
	d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &b->afunc);
	d3d9device->GetRenderState(D3DRS_ALPHAREF, &b->aref);
}

void
vehGlassHandBack(const VehGlassAlphaState *saved,
                 const VehGlassDeviceBundle *during,
                 const char *className, const char *texName)
{
	// Hand back the exact saved bundle through the ONE three-layer chokepoint
	// (rw cache + RW driver cache + raw device). Every member is forced by
	// the glass/light draw: blend enable/factors/BLENDOP + the full alpha-test
	// bundle (enable/function/ref).
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, saved->drvBlend);
	pipeDeviceStateSet(D3DRS_SRCBLEND, saved->drvSrc);
	pipeDeviceStateSet(D3DRS_DESTBLEND, saved->drvDst);
	pipeDeviceStateSet(D3DRS_BLENDOP, saved->drvOp);
	pipeDeviceStateSet(D3DRS_ALPHATESTENABLE, saved->drvATest);
	pipeDeviceStateSet(D3DRS_ALPHAFUNC, saved->drvAFunc);
	pipeDeviceStateSet(D3DRS_ALPHAREF, saved->drvARef);
	// Restore the exact L1 rw-cache snapshot as well: the rw domain value can
	// differ from the D3D twin conversion where the entry layers disagreed —
	// the hand-back is the identity restore, not a canonicalisation.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)saved->rwVtxAlpha);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)saved->rwSrc);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)saved->rwDst);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)saved->rwAFunc);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)saved->rwARef);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)saved->rwAddr);

	// Bounded [Glass] receipt: first 16 draws of the run. Shows what the draw
	// used on the DEVICE (blend must read TRUE) and whether the post-draw
	// hand-back re-agrees with the saved bundle on all three layers.
	enum { VEHGLASS_RECEIPT_MAX = 16 };
	static unsigned int s_glassDraw = 0;
	if(s_glassDraw < (unsigned int)VEHGLASS_RECEIPT_MAX){
		const unsigned int draw = s_glassDraw++;
		VehGlassDeviceBundle postDev;
		vehGlassAlphaReadDevice(&postDev);
		DWORD l2Blend = 0, l2Src = 0, l2Dst = 0, l2Op = 0, l2ATest = 0, l2AFunc = 0, l2ARef = 0;
		RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &l2Blend);
		RwD3D9GetRenderState(D3DRS_SRCBLEND, &l2Src);
		RwD3D9GetRenderState(D3DRS_DESTBLEND, &l2Dst);
		RwD3D9GetRenderState(D3DRS_BLENDOP, &l2Op);
		RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &l2ATest);
		RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &l2AFunc);
		RwD3D9GetRenderState(D3DRS_ALPHAREF, &l2ARef);
		RwUInt32 rwVtx = 0, rwSrc = 0, rwDst = 0, rwAF = 0, rwAR = 0, rwAddr = 0;
		RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwVtx);
		RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
		RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &rwAF);
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &rwAR);
		RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS, &rwAddr);
		const bool devOk = postDev.blend == saved->drvBlend &&
		                   postDev.src == saved->drvSrc &&
		                   postDev.dst == saved->drvDst &&
		                   postDev.op == saved->drvOp &&
		                   postDev.atest == saved->drvATest &&
		                   postDev.afunc == saved->drvAFunc &&
		                   postDev.aref == saved->drvARef;
		const bool l2Ok = l2Blend == saved->drvBlend && l2Src == saved->drvSrc &&
		                  l2Dst == saved->drvDst && l2Op == saved->drvOp &&
		                  l2ATest == saved->drvATest && l2AFunc == saved->drvAFunc &&
		                  l2ARef == saved->drvARef;
		const bool rwOk = rwVtx == saved->rwVtxAlpha && rwSrc == saved->rwSrc &&
		                  rwDst == saved->rwDst && rwAF == saved->rwAFunc &&
		                  rwAR == saved->rwARef && rwAddr == saved->rwAddr;
		const int restored = (devOk && l2Ok && rwOk) ? 1 : 0;
		dbglog("[Glass] class=%s blend=%lu atest=%lu af=%lu aref=%lu restored=%d "
		       "src=%lu dst=%lu op=%lu devOk=%d l2Ok=%d rwOk=%d "
		       "saved(blend=%lu atest=%lu af=%lu aref=%lu) draw=%u tex='%s'",
		       className ? className : "?", (unsigned long)during->blend,
		       (unsigned long)during->atest, (unsigned long)during->afunc,
		       (unsigned long)during->aref, restored,
		       (unsigned long)during->src, (unsigned long)during->dst,
		       (unsigned long)during->op,
		       devOk ? 1 : 0, l2Ok ? 1 : 0, rwOk ? 1 : 0,
		       (unsigned long)saved->drvBlend, (unsigned long)saved->drvATest,
		       (unsigned long)saved->drvAFunc, (unsigned long)saved->drvARef,
		       draw, texName ? texName : "");
	}
	// Constants and texture binds are not part of the restore above, so both
	// receipts still describe the draw that just ended.
	taxiGlassFinalReceipt();
	trimBlueReceipt();
}
