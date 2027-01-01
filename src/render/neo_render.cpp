#include "skygfx.h"
#include "neo.h"
#include "neo_state.h"
#include <DirectXMath.h>
#include <cmath>

enum {
	LOC_combined    = 0,
	LOC_world       = 4,
	LOC_tex         = 8,
	LOC_eye         = 12,
	LOC_directDir   = 13,
	LOC_ambient     = 15,
	LOC_matCol      = 16,
	LOC_directCol   = 17,
	LOC_lightDir    = 18,
	LOC_lightCol    = 24,

	LOC_directSpec  = 30,	// for carpipe
	LOC_reflProps   = 31,
	LOC_surfProps	= 32,
};
WRAPPER void CRenderer__RenderRoads(void) { EAXJMP(0x553A10); }
WRAPPER void CRenderer__RenderEverythingBarRoads(void) { EAXJMP(0x553AA0); }
WRAPPER void CRenderer__RenderFadingInEntities(void) { EAXJMP(0x5531E0); }
WRAPPER void CRenderer__RenderFadingInUnderwaterEntities(void) { EAXJMP(0x553220); }
void
CarPipe::RenderReflectionScene(void)
{
	// FIX E (fog leak, old :115): the original set FOGENABLE=0 through
	// the rw cache only and NEVER restored it — fog-off leaked into the
	// cache for everything rendered after this call, on BOTH callers
	// (CarPipe::RenderEnvTex below AND envmap.cpp
	// RenderSphereReflections, the live CAR_MOBILE/CAR_ENV/CAR_MODERN
	// path). Now: save all three layers, disable on all three layers,
	// restore unconditionally.
	//
	// RF7 (parity with the sphere span's guard discipline): the restore is
	// the tail of an outer __try/__finally, so a fault in the disable step,
	// in the renderers, or in the inner __except handler cannot skip it.
	// The same finally hands back the env-map feedback flag
	// (gRenderingSpheremap, checked by every consuming callback) and the
	// raw geometry state block the world renderers rewrite, via the shared
	// Save/RestoreRawGeomStates pair (rw cache + driver pending + device).
	// C2712-safe: every local is POD (snapshot struct, DWORD array, bool).
	CarFogState3L fog;
	DWORD rawGeom[RAW_GEOM_STATE_COUNT] = { 0 };
	bool rawGeomSaved = false;
	bool spheremapSaved = gRenderingSpheremap;

	carFogSave3L(&fog);
	// Receipt: what this span renders and the state it starts from.
	if(dbglog_throttle("NeoRender_refl")){
		RwCamera *sceneCam = Scene.camera;
		dbglog("[NeoRender] RenderReflectionScene enter: spheremapIn=%d sceneCam=%p fog(rw=%lu drv=%lu dev=%lu) reflPos=(%.1f,%.1f,%.1f)",
			(int)spheremapSaved, (void*)sceneCam,
			(unsigned long)fog.rw, (unsigned long)fog.drv, (unsigned long)fog.dev,
			reflectionCamPos.x, reflectionCamPos.y, reflectionCamPos.z);
	}
	// Cull parity with envmap.cpp's RenderReflectionScene: the
	// GetIsOnScreen hook measures against reflectionCamPos while
	// sphereRadius != 0. The sphere span seeds it before this call;
	// seeding here keeps the function correct for every caller.
	reflectionCamPos = TheCamera.GetPosition();

	__try {
		// Inside the fence: a fault mid-snapshot leaves rawGeomSaved false,
		// so the finally restores fog but never replays a partial snapshot.
		rawGeomSaved = SaveRawGeomStates(rawGeom);
		carFogDisable3L();
		gRenderingSpheremap = true;
		__try {
			CRenderer__RenderRoads();
			CRenderer__RenderEverythingBarRoads();
			CRenderer__RenderFadingInEntities();
		} __except(EXCEPTION_EXECUTE_HANDLER){
			if(dbglog_throttle("envtex_scene"))
				dbglog("[EnvTex] RenderReflectionScene FAULT code=0x%08X — env map partial, restores run in the outer __finally",
					GetExceptionCode());
		}
	} __finally {
		gRenderingSpheremap = spheremapSaved;
		// Raw block first: its canonical on-state pass also writes the rw
		// fog cache, and carFogRestore3L below is the final authority on fog.
		if(rawGeomSaved)
			CarCheckedRawGeomRestore(rawGeom);
		carFogRestore3L(&fog);
	}
}
//
// Rendering
//
void
UploadLightColorWithSpecular(RpLight *light, int loc)
{
	float c[4];
	if(!light){
		pipeUploadZero(loc);
		return;
	}
	if(RpLightGetFlags(light) & rpLIGHTLIGHTATOMICS){
		Color s = CarPipe::specColor.Get();
		c[0] = light->color.red * s.a;
		c[1] = light->color.green * s.a;
		c[2] = light->color.blue * s.a;
		c[3] = 1.0f;
		// Finite gate: NaN/Inf in the light/spec colour would upload straight
		// into c17..c23 (NaN propagates as black in SM3.0).
		for(int i = 0; i < 4; i++)
			if(!std::isfinite(c[i]))
				c[i] = i == 3 ? 1.0f : 0.0f;
		RwD3D9SetVertexShaderConstant(loc, (void*)c, 1);
	}else
		pipeUploadZero(loc);
}
void
CarPipe::ShaderSetup(RpAtomic *atomic)
{
	float worldMat[16], combined[16];
	DirectX::XMMATRIX texMat;
	RwCamera *cam = (RwCamera*)RWSRCGLOBAL(curCamera);

	if(!atomic)
		return;
	pipeGetComposedTransformMatrix(atomic, combined);
	RwFrame *atomicFrame = RpAtomicGetFrame(atomic);
	if(atomicFrame){
		RwMatrix *atomicLTM = RwFrameGetLTM(atomicFrame);
		if(atomicLTM)
			RwToD3DMatrix(&worldMat, atomicLTM);
		else
			memset(worldMat, 0, sizeof(worldMat));
	}else
		memset(worldMat, 0, sizeof(worldMat));
	RwD3D9SetVertexShaderConstant(LOC_combined, (void*)&combined, 4);
	RwD3D9SetVertexShaderConstant(LOC_world, (void*)&worldMat, 4);
	texMat = DirectX::XMMatrixIdentity();
	RwD3D9SetVertexShaderConstant(LOC_tex, (void*)&texMat, 4);

	RwMatrix *camfrm = NULL;
	RwFrame *camFrame = cam ? RwCameraGetFrame(cam) : NULL;
	if(camFrame)
		camfrm = RwFrameGetLTM(camFrame);
	
	// c12 contract (eye, float3): upload a full 4-float register, never the
	// 3-float RwV3d itself (a 1-register upload reads 4 bytes past its end
	// and pins the shader to the stack layout - same class as the c31/c32
	// overreads fixed below).
	float eyePos[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	if(camfrm){
		RwV3d *p = RwMatrixGetPos(camfrm);
		if(p){
			eyePos[0] = p->x;
			eyePos[1] = p->y;
			eyePos[2] = p->z;
		}
	}
	RwD3D9SetVertexShaderConstant(LOC_eye, eyePos, 1);

	// Use shared timecycle ambient (single source of truth for all pipelines)
	extern int* CGame__currArea;
	bool isInterior = (CGame__currArea != NULL && *CGame__currArea != 0);
	// vehicle-lamp-lighting (darkening-disable.md §2.7 residual 2): the
	// position-dependent NO_RAIN darkening class is KILLED. isSheltered used
	// CCullZones::PlayerNoRain() (tunnels/awnings/bridges/garages) to multiply
	// the CAR_NEO vehicle ambient by 0.55 - cars dimmed under cover while the
	// road/peds kept full light. Neutralised: false, dampening deleted, the
	// predicate is no longer called here (same ambient law as the PBR path).
	const bool isSheltered = false;
	(void)isInterior;
	RwRGBAReal tcAmbient = GetTimecycleAmbient();
	if(isSheltered){
		// KILLED: was ambient x0.55 inside NO_RAIN volumes.
	}

	// Finite gate on the timecycle ambient (NaN -> 0 channel; the ambient
	// pipeline already repairs, this protects the CAR_NEO upload itself).
	if(!std::isfinite(tcAmbient.red)) tcAmbient.red = 0.0f;
	if(!std::isfinite(tcAmbient.green)) tcAmbient.green = 0.0f;
	if(!std::isfinite(tcAmbient.blue)) tcAmbient.blue = 0.0f;
	if(!std::isfinite(tcAmbient.alpha)) tcAmbient.alpha = 1.0f;

	// Upload timecycle ambient directly
	RwD3D9SetVertexShaderConstant(LOC_ambient, &tcAmbient, 1);
	UploadLightColorWithSpecular(pDirect, LOC_directCol);	// NOT actually used
	pipeUploadLightDirection(pDirect, LOC_directDir);

	for(int i = 0; i < 6; i++){
		RpLight *extra = (pExtraDirectionals != NULL) ? pExtraDirectionals[i] : NULL;
		if(i < NumExtraDirLightsInWorld && extra != NULL && RpLightGetType(extra) == rpLIGHTDIRECTIONAL){
			pipeUploadLightDirection(extra, LOC_lightDir+i);
			UploadLightColorWithSpecular(extra, LOC_lightCol+i);
		}else{
			pipeUploadZero(LOC_lightDir+i);
			pipeUploadZero(LOC_lightCol+i);
		}
	}

	Color spec = specColor.Get();
	spec.r *= spec.a;
	spec.g *= spec.a;
	spec.b *= spec.a;
	if(!std::isfinite(spec.r)) spec.r = 0.0f;
	if(!std::isfinite(spec.g)) spec.g = 0.0f;
	if(!std::isfinite(spec.b)) spec.b = 0.0f;
	if(!std::isfinite(spec.a)) spec.a = 0.0f;
	RwD3D9SetVertexShaderConstant(LOC_directSpec, (void*)&spec, 1);
}
void
CarPipe::DiffusePass(RxD3D9ResEntryHeader *header, RpAtomic *atomic)
{
	RxD3D9InstanceData *inst;
	CustomEnvMapPipeMaterialData *envData;
	int noRefl;
	CarStage0State stage0;

	if(!header || !atomic || !config)
		return;
	inst = (RxD3D9InstanceData*)&header[1];

	// Pre-seeded (never bare): a failed RwRenderStateGet leaves the
	// out-param untouched, so garbage must never reach the restore below.
	RwUInt32 savedSrc = rwBLENDSRCALPHA;
	RwUInt32 savedDst = rwBLENDINVSRCALPHA;
	RwUInt32 savedVtxAlpha = FALSE;
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &savedSrc);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &savedDst);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &savedVtxAlpha);
	carStage0Save(&stage0);

	// s1 = reflection env map. Never bind the capture RT / a dead texture:
	// while gRenderingSpheremap is set the env raster IS the render target
	// (D3D9 feedback loop -> unreadable/black reflection), and after a device
	// reset reflectionTex can outlive its raster. Same gate as the legacy
	// vehicle callbacks (vehPlanGlassSamplers/EnvPBR: reflectionTex : NULL).
	RwTexture *reflTex = reflectionTex;
	const char *reflGate = "ok";
	if(gRenderingSpheremap){
		reflTex = NULL;
		reflGate = "spheremap";
	}else if(reflTex == NULL || reflTex->raster == NULL){
		reflTex = NULL;
		reflGate = "noRaster";
	}
	RwD3D9SetTexture(reflTex, 1);
	RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_LERP);
//	RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	RwD3D9SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
	RwD3D9SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	RwD3D9SetTextureStageState(1, D3DTSS_COLORARG0, D3DTA_SPECULAR);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_CURRENT);

	RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(3, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(3, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)1);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);

	// Creation failure leaves the handle NULL (CreateShaders logs it); never
	// bind NULL and never draw with whatever shader the previous pass left bound.
	bool pass1VsOk = vertexShaderPass1 != NULL;
	if(pass1VsOk)
		RwD3D9SetVertexShader(vertexShaderPass1);
	else if(dbglog_throttle("neo_pass1_vs"))
		dbglog("[NEO] DiffusePass: vertexShaderPass1 NULL -> draw skipped");

	noRefl = CVisibilityPlugins__GetAtomicId(atomic) & 0x6000;

	// Receipt: what this pass draws and the texture/VS binds it chose.
	if(dbglog_throttle("NeoRender_diffuse")){
		dbglog("[NeoRender] DiffusePass: atomic=%p meshes=%u vs1=%d s1=%s reflTex=%p spheremap=%d noRefl=%d blend=%d/%d",
			(void*)atomic, (unsigned)header->numMeshes, (int)pass1VsOk, reflGate,
			(void*)reflTex, (int)gRenderingSpheremap, noRefl ? 1 : 0,
			(int)savedSrc, (int)savedDst);
	}

	for(uint i = 0; i < header->numMeshes; i++){
		RpMaterial *material = inst->material;
		// A NULL material would make the plugin read below a wild deref;
		// there is nothing to draw for this mesh either way.
		if(material == NULL){
			inst++;
			continue;
		}
		// Neutral fallback on a NULL (or raster-less) material texture:
		// pipeSetTexture maps NULL to gpWhiteTexture, but a texture whose
		// raster was never attached would leave the previous pass's binding
		// on stage 0. Raw SetTexture(NULL, 0) is the last resort (the
		// fixed-function stage then samples white).
		RwTexture *matTex = material->texture;
		if(matTex == NULL || matTex->raster == NULL)
			matTex = gpWhiteTexture;
		pipeSetTexture(matTex, 0);
		// have to set these after the texture, RW sets texture stage states automatically
		// ^ still true in d3d9? i think not but can't be bothered to find out
		RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
		RwD3D9SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
		RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_TEXTURE);
		RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
		RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
		RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_TEXTURE);

		envData = *RWPLUGINOFFSET(CustomEnvMapPipeMaterialData*, material, CCustomCarEnvMapPipeline__ms_envMapPluginOffset);

		RwUInt32 materialFlags = *(RwUInt32*)&material->surfaceProps.specular;
		bool hasEnv  = !!(materialFlags & 3);
		int matfx = RpMatFXMaterialGetEffects(material);
		if(matfx != rpMATFXEFFECTENVMAP)
			hasEnv = false;
		// Plugin-pointer NULL guard (same discipline as the PBR twin's
		// envMat guard): material flags + MatFX effect can say "env-mapped"
		// while the plugin slot was never allocated and hands back NULL -
		// GetShininess() below would deref it.
		if(!envData)
			hasEnv = false;

		Color c = diffColor.Get();
		Color diff(c.r*c.a, c.g*c.a, c.b*c.a, 1.0f-c.a);
		RwRGBAReal mat;
		RwRGBARealFromRwRGBA(&mat, &material->color);
		mat.red = mat.red*diff.a + diff.r;
		mat.green = mat.green*diff.a + diff.g;
		mat.blue = mat.blue*diff.a + diff.b;
		RwD3D9SetVertexShaderConstant(LOC_matCol, (void*)&mat, 1);

		// Rebuild by NAME in the documented c32 contract order instead of
		// memcpy'ing the 3-float RwSurfaceProperties: a 1-register upload of
		// that struct reads 4 bytes past its end (stack overread) and pinned
		// the shader to the struct layout. neoVehiclePass1VS reads
		// .x=ambient / .z=diffuse; .w is unread, zero-init for determinism.
		float surfprops[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		surfprops[0] = material->surfaceProps.ambient;
		surfprops[1] = material->surfaceProps.specular;
		surfprops[2] = material->surfaceProps.diffuse;
		RwD3D9SetVertexShaderConstant(LOC_surfProps, surfprops, 1);

		// c31 contract order (shininess, fresnel, unused, power). The shader
		// reads .x/.y/.w only, but .z must still be deterministic: the old
		// bare array uploaded stack garbage for it.
		float reflProps[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		reflProps[0] = hasEnv && !noRefl ? envData->GetShininess() * 8.0f * config->neoShininessMult : 0.0f;
		reflProps[1] = fresnel.Get();
		reflProps[3] = power.Get();
		// Non-finite gate (shininess/fresnel/power come from plugin data +
		// tweak table): NaN/Inf would upload into c31 and poison the VS.
		if(!std::isfinite(reflProps[0])) reflProps[0] = 0.0f;
		if(!std::isfinite(reflProps[1])) reflProps[1] = 0.4f;
		if(!std::isfinite(reflProps[3])) reflProps[3] = 18.0f;
		RwD3D9SetVertexShaderConstant(LOC_reflProps, (void*)reflProps, 1);

		if(pass1VsOk)
			D3D9RenderDual(config->dualPassVehicle, header, inst);
		inst++;
	}

	// FIX (state integrity): DiffusePass forced the six stage-0 color/alpha
	// ops per material and restored NONE of them, so this material's
	// MODULATE/DIFFUSE/TEXTURE setup governed every later draw (SpecularPass
	// included) until something else happened to overwrite it. Stage states
	// have no rw cache, so the raw device snapshot is the whole restore. Not
	// restored here: the stage-0 texture RASTER - that is the per-material
	// bind itself, superseded by the callback tail's RwD3D9SetTexture(NULL,
	// 1..3) and by the next pass's own binds.
	carStage0Restore(&stage0);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)savedSrc);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)savedDst);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)savedVtxAlpha);
}
void
CarPipe::SpecularPass(RxD3D9ResEntryHeader *header, RpAtomic *atomic)
{
	CarSpecState3L spec;
	RwBool lighting = FALSE;	// pre-seeded: never gate spec on a failed Get
	RxD3D9InstanceData *inst;
	CustomSpecMapPipeMaterialData *specData;

	if(!header || !atomic || !config)
		return;
	if(CVisibilityPlugins__GetAtomicId(atomic) & 0x6000)
		return;
	inst = (RxD3D9InstanceData*)&header[1];

	carSpecSave3L(&spec);

	// Force on ALL three layers: a layer-1-only set no-ops against a stale
	// cache and can never repair a device-side drift.
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, FALSE);
	pipeDeviceStateSet(D3DRS_FOGENABLE, FALSE);
	pipeDeviceStateSet(D3DRS_SRCBLEND, D3DBLEND_ONE);
	pipeDeviceStateSet(D3DRS_DESTBLEND, D3DBLEND_ONE);
	pipeDeviceStateSet(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
	RwD3D9SetTexture(NULL, 0);
	RwD3D9SetTexture(NULL, 1);
	RwD3D9SetTexture(NULL, 2);
	RwD3D9SetTexture(NULL, 3);
	// Creation failure leaves the handle NULL (CreateShaders logs it); never
	// bind NULL and never draw with whatever shader the previous pass left bound.
	bool pass2VsOk = vertexShaderPass2 != NULL;
	if(pass2VsOk)
		RwD3D9SetVertexShader(vertexShaderPass2);
	else if(dbglog_throttle("neo_pass2_vs"))
		dbglog("[NEO] SpecularPass: vertexShaderPass2 NULL -> draw skipped");
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, TRUE);

	RwD3D9GetRenderState(D3DRS_LIGHTING, &lighting);

	float lightmult = 1.85f * CCustomCarEnvMapPipeline__m_EnvMapLightingMult;
	if(!std::isfinite(lightmult) || lightmult < 0.0f)
		lightmult = 0.0f;
	for(uint i = 0; i < header->numMeshes; i++){
		RpMaterial *material = inst->material;
		// NULL material: the plugin read below would be a wild deref.
		if(material == NULL){
			inst++;
			continue;
		}
		RwUInt32 materialFlags = *(RwUInt32*)&material->surfaceProps.specular;
		bool hasSpec = !((materialFlags & 4) == 0 || !lighting) && material->color.alpha > 0;
		int matfx = RpMatFXMaterialGetEffects(material);
		if(matfx != rpMATFXEFFECTENVMAP)
			hasSpec = false;

		if(hasSpec){
			specData = *RWPLUGINOFFSET(CustomSpecMapPipeMaterialData*, material, CCustomCarEnvMapPipeline__ms_specularMapPluginOffset);
			// Plugin-pointer NULL guard (PBR twin discipline): the flags say
			// "specular" but an unallocated plugin slot hands back NULL, and
			// specData->specularity below would deref it. Skip the draw too -
			// it would run with the previous constant.
			if(specData){
				// c32 contract order (ambient, specular, diffuse, 0). Pass2 reads
				// only .y=specular, but the old uninitialized RwSurfaceProperties
				// uploaded stack garbage for .ambient/.diffuse and read 4 bytes
				// past the struct. Zero-init all four; clamp spec to [0,1].
				float surfprops[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
				surfprops[1] = specData->specularity*5.0f*config->neoSpecularityMult*lightmult;
				// NaN-safe clamp: the old `> 1` / `< 0` pair both pass false
				// for NaN and uploaded NaN into c32 (black specular/NaN bleed).
				if(!std::isfinite(surfprops[1]) || surfprops[1] < 0.0f) surfprops[1] = 0.0f;
				else if(surfprops[1] > 1.0f) surfprops[1] = 1.0f;
				RwD3D9SetVertexShaderConstant(LOC_surfProps, surfprops, 1);
				if(pass2VsOk)
					D3D9Render(header, inst);
			}
		}
		inst++;
	}
	// FIX (state integrity): restore through pipeDeviceStateSet so L1/L2/L3
	// all leave on the captured value - the old layer-1-only restore left a
	// device drift in place (and its forced values had never reached L2/L3).
	carSpecRestore3L(&spec);
}
