// main_grass.cpp - role "grass", split out of main.cpp.
// Function bodies unchanged; only file placement and, where a symbol
// crosses a TU, its linkage changed. Shared declarations:
// main_internal.h.
#include "main_internal.h"

void *grassPixelShader;

WRAPPER double CTimeCycle_GetAmbientRed(void) { EAXJMP(0x560330); }
WRAPPER double CTimeCycle_GetAmbientGreen(void) { EAXJMP(0x560340); }
WRAPPER double CTimeCycle_GetAmbientBlue(void) { EAXJMP(0x560350); }


RpAtomic *(*plantTab0)[4] = (RpAtomic *(*)[4])0xC039F0;
RpAtomic *(*plantTab1)[4] = (RpAtomic *(*)[4])0xC03A00;

// Atomic-level alpha probe (same semantics as D3D9RenderDual's hasAlpha /
// main_ped.cpp atomicHasAlpha): any material colour alpha or prelit vertex
// alpha below 255 means the atomic can actually produce a blended mesh, the
// only case the two-leg dual pass helps. Material colours change per TriPlant
// (alpha fade), so they are scanned each call; the prelit vertex scan is
// memoised per geometry identity.
struct GrassPrelitAlphaEntry
{
	RpGeometry *geom;
	RwRGBA *preLitLum;
	RwInt32 numVertices;
	bool valid;
	bool hasAlpha;
};
static GrassPrelitAlphaEntry s_grassPrelitAlpha[8];

static bool
grassPrelitHasAlpha(RpGeometry *geom)
{
	GrassPrelitAlphaEntry &e = s_grassPrelitAlpha[((uintptr_t)geom >> 4) & 7];
	if(e.valid && e.geom == geom && e.preLitLum == geom->preLitLum && e.numVertices == geom->numVertices)
		return e.hasAlpha;
	bool hasAlpha = false;
	if(geom->preLitLum){
		const RwRGBA *c = geom->preLitLum;
		for(RwInt32 i = 0; i < geom->numVertices; i++)
			if(c[i].alpha != 255){
				hasAlpha = true;
				break;
			}
	}
	e.geom = geom;
	e.preLitLum = geom->preLitLum;
	e.numVertices = geom->numVertices;
	e.hasAlpha = hasAlpha;
	e.valid = true;
	return hasAlpha;
}

static bool
grassAtomicHasAlpha(RpAtomic *atomic)
{
	RpGeometry *geom = atomic ? atomic->geometry : NULL;
	if(!geom)
		return false;
	if(geom->matList.materials){
		for(RwInt32 i = 0; i < geom->matList.numMaterials; i++){
			RpMaterial *m = geom->matList.materials[i];
			if(m && m->color.alpha != 255)
				return true;
		}
	}
	return grassPrelitHasAlpha(geom);
}

RpAtomic*
grassRenderCallback(RpAtomic *atomic)
{
	RpAtomic *ret = NULL;
	int cullPatched = 0;
	RwRGBAReal color = { 0.0f, 0.0, 1.0f, 1.0f };

	if(atomic == NULL){
		static bool s_loggedNullAtomic = false;
		if(!s_loggedNullAtomic){
			s_loggedNullAtomic = true;
			dbglog("grassRenderCallback: NULL atomic (skipped)");
		}
		return NULL;
	}

	void *savedDefaultPS = gpCurrentPixelShaderForDefaultCallbacks;
	if(config && config->ps2ModulateGrass){
		RpGeometry *geom = atomic->geometry;
		RpMaterial *mat = NULL;
		if(geom && geom->matList.materials && geom->matList.numMaterials > 0)
			mat = geom->matList.materials[0];
		if(grassPixelShader == NULL){
			static bool s_loggedNoShader = false;
			if(!s_loggedNoShader){
				s_loggedNoShader = true;
				dbglog("grassRenderCallback: ps2ModulateGrass=1 but grass PS is NULL (vanilla fallback)");
			}
		}else if(mat == NULL){
			static bool s_loggedNoMaterial = false;
			if(!s_loggedNoMaterial){
				s_loggedNoMaterial = true;
				dbglog("grassRenderCallback: ps2ModulateGrass=1 but atomic=%p has no material 0 (vanilla fallback)", (void*)atomic);
			}
		}else{
			gpCurrentPixelShaderForDefaultCallbacks = grassPixelShader;
			RwRGBARealFromRwRGBA(&color, &mat->color);
			RwD3D9SetPixelShaderConstant(0, &color, 1);
		}
	}

	// No RwRenderStateGet round-trip here: a failed Get leaves the
	// out-param untouched (uninitialized) and a device-domain value
	// (e.g. D3DCULL_CCW=3) re-entered into RwRenderStateSet is read
	// as rwCULLMODECULLFRONT — hiding one-sided geometry downstream.
	// Patch only when asked; restore to the known-good SA default.
	if(config && !config->backfaceCull){
		RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLNONE);
		cullPatched = 1;
	}

	RxPipeline *pipe;
	// Pre-seeded (never bare): a failed RwRenderStateGet leaves the out-param
	// untouched, and the restore below pushes these straight back — an
	// uninitialized func/ref must never reach the device. Same convention as
	// D3D9RenderDual above and CSkidmarks__Render below.
	int alphatest = rwALPHATESTFUNCTIONGREATEREQUAL;
	int alpharef = 1;
	int zwrite = TRUE;
	pipe = atomic->pipeline;
	if(pipe == NULL){
		DWORD scene = *(DWORD*)0xC97B24;
		if(scene != 0)
			pipe = *(RxPipeline**)(scene+0x3C+dword_C9BC60);
	}
	if(pipe == NULL){
		static bool s_loggedNoPipe = false;
		if(!s_loggedNoPipe){
			s_loggedNoPipe = true;
			dbglog("grassRenderCallback: atomic=%p has no pipeline (render skipped)", (void*)atomic);
		}
	}else{
		// SEH fence: the shader/cull/dual-pass states forced below must be
		// restored even if RxPipelineExecute faults mid-draw (same frame-SEH
		// convention as CClouds__Render_hygiene / renderMoonMaskBody). All
		// locals here are POD (C2712-safe).
		static DWORD s_grassFaultCode;
		bool faulted = false;
		bool dualActive = false;
		__try {
			if(config && config->dualPassGrass && config->zwriteThresholdGrass > 0){
				// Mirror D3D9RenderDual's `dual && hasAlpha && zwrite` gate: never
				// force ZWRITE-on twice for a no-alpha mesh (leg 2 is pure overdraw
				// with blending off) and never flip a ZWRITE-off pass to depth-writing
				// and leave it that way for the next consumer.
				RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, (void*)&zwrite);
				bool hasAlpha = grassAtomicHasAlpha(atomic);
				if(zwrite && hasAlpha){
					// Capture + sanitize the saved func/ref BEFORE any state is
					// written (a fault before the restore must still have a clean
					// pair to replay). Clamp the threshold to 254: at 255 leg 1
					// (GREATEREQUAL@255) rejects nothing but leg 2 (LESS@255) also
					// rejects fully-opaque texels — latent blank-everything mode.
					RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, (void*)&alphatest);
					RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)&alpharef);
					if(alphatest < rwALPHATESTFUNCTIONNEVER || alphatest > rwALPHATESTFUNCTIONALWAYS)
						alphatest = rwALPHATESTFUNCTIONGREATEREQUAL;
					if(alpharef < 0) alpharef = 0;
					if(alpharef > 255) alpharef = 255;
					int zt = config->zwriteThresholdGrass;
					if(zt > 254) zt = 254;
					// Two-layer leg states (see setAlphaTestTwoLayer): the old rw-only
					// writes let a drifted device run the same test for both legs.
					dualActive = true;
					setZWriteTwoLayer(TRUE);
					setAlphaTestTwoLayer(rwALPHATESTFUNCTIONGREATEREQUAL, zt);
					RxPipelineExecute(pipe, atomic, 1);
					setZWriteTwoLayer(FALSE);
					setAlphaTestTwoLayer(rwALPHATESTFUNCTIONLESS, zt);
					pipe = RxPipelineExecute(pipe, atomic, 1);
					setZWriteTwoLayer(zwrite ? TRUE : FALSE);
					setAlphaTestTwoLayer((RwUInt32)alphatest, alpharef);
					dualActive = false;
				}else{
					static bool s_loggedSkipNoZwrite = false;
					static bool s_loggedSkipNoAlpha = false;
					if(!zwrite && !s_loggedSkipNoZwrite){
						s_loggedSkipNoZwrite = true;
						dbglog("[Grass] dual pass skipped: entry ZWRITE=0 (single pass)");
					}
					if(!hasAlpha && !s_loggedSkipNoAlpha){
						s_loggedSkipNoAlpha = true;
						dbglog("[Grass] dual pass skipped: atomic=%p has no alpha (single pass)", (void*)atomic);
					}
					pipe = RxPipelineExecute(pipe, atomic, 1);
				}
			}else
				pipe = RxPipelineExecute(pipe, atomic, 1);
		} __except((s_grassFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)) {
			faulted = true;
			if(dualActive){
				setZWriteTwoLayer(zwrite ? TRUE : FALSE);
				setAlphaTestTwoLayer((RwUInt32)alphatest, alpharef);
			}
			if(dbglog_throttle("grass_fault"))
				dbglog("grassRenderCallback: FAULT code=0x%08X atomic=%p - states restored, draw skipped",
					s_grassFaultCode, (void*)atomic);
		}
		ret = (!faulted && pipe) ? atomic : NULL;
	}

	if(cullPatched)
		RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLBACK);
	gpCurrentPixelShaderForDefaultCallbacks = savedDefaultPS;

	return ret;
}


int tmpintensity;
RwTexture **tmptexture = (RwTexture**)0xc02dc0;
RwRGBA *CPlantMgr_AmbientColor = (RwRGBA*)0xC03A44;

RpMaterial*
setTextureAndColor(RpMaterial *material, RwRGBA *color)
{
	RwTexture *texture;
	RwRGBA newcolor;
	uint col[3];

	if(material == NULL || color == NULL){
		static bool s_loggedNullArgs = false;
		if(!s_loggedNullArgs){
			s_loggedNullArgs = true;
			dbglog("setTextureAndColor: NULL arg (material=%p color=%p) -> skipped", (void*)material, (void*)color);
		}
		return material;
	}

	texture = *tmptexture;
	col[0] = color->red;
	col[1] = color->green;
	col[2] = color->blue;
	if(config && config->grassAddAmbient){
		col[0] += CTimeCycle_GetAmbientRed()*255;
		col[1] += CTimeCycle_GetAmbientGreen()*255;
		col[2] += CTimeCycle_GetAmbientBlue()*255;
		if(col[0] > 255) col[0] = 255;
		if(col[1] > 255) col[1] = 255;
		if(col[2] > 255) col[2] = 255;
	}
	newcolor.red = (tmpintensity * col[0]) >> 8;
	newcolor.green = (tmpintensity * col[1]) >> 8;
	newcolor.blue = (tmpintensity * col[2]) >> 8;
	newcolor.alpha = color->alpha;
	material->color = newcolor;
	if(material->texture != texture)
		RpMaterialSetTexture(material, texture);
	return material;
}

void __declspec(naked)
fixSeed(void)
{
	_asm{
	// 0x5DADB7
		mov	ecx, [config]
		cmp	[ecx+8], 0	// fixGrassPlacement
		jle	dontfix
		mov	ecx, [esp+54h]
		mov	ebx, [ecx+eax*4]
		mov	ebp, [ebx+4]
		lea	edi, [ebp+10h]
		mov	eax, [esi+48h]

		push	5DADCCh
		retn

	dontfix:
		fld	dword ptr [esi+48h]
		mov	ecx, [esp+54h]
		push	5DADBEh
		retn

	}
}

// copy color as is and save intensity (eax) for use in setTextureAndColor() later
void __declspec(naked)
saveIntensity(void)
{
	_asm{
	// 0x5DAE61
		movzx	eax, byte ptr [esi+44h]
		mov	[tmpintensity], eax
		mov	al, byte ptr [esi+40h]	// color
		mov	cl, byte ptr [esi+41h]
		mov	dl, byte ptr [esi+42h]
		mov     byte ptr [esp+10h], al	// local variable color
		mov     byte ptr [esp+11h], cl
		mov     byte ptr [esp+12h], dl
		mov     eax, [esi+3Ch]	// code expects texture in eax
		push	5DAEB7h
		retn
	}
}

char
CPlantMgr_Initialise(void)
{
	char (*oldfunc)(void) = (char (*)(void))0x5DD910;
	char ret;
	ret = oldfunc();

	// Same-device re-entry guard: player-init/restart can call CPlantMgr::
	// Initialise again; creating the shader over an existing live object would
	// leak one IDirect3DPixelShader9 per call. A device-pointer change means the
	// old shader belonged to the previous device (released with it) - recreate.
	static IDirect3DDevice9 *s_grassPSDevice = NULL;
	if(grassPixelShader != NULL && s_grassPSDevice == d3d9device){
		dbglog("CPlantMgr_Initialise: grass PS already created on this device (%p) - reuse", grassPixelShader);
	}else{
		grassPixelShader = NULL;
		HRSRC resource = FindResource(dllModule, MAKEINTRESOURCE(IDR_GRASSPS), RT_RCDATA);
		if(!resource){
			dbglog("CPlantMgr_Initialise: FindResource(IDR_GRASSPS) failed");
		}else{
			RwUInt32 *shader = (RwUInt32*)LoadResource(dllModule, resource);
			if(!shader){
				dbglog("CPlantMgr_Initialise: LoadResource(IDR_GRASSPS) failed");
			}else{
				RwBool ok = RwD3D9CreatePixelShader(shader, &grassPixelShader);
				FreeResource(shader);
				if(!ok || grassPixelShader == NULL){
					grassPixelShader = NULL;
					dbglog("CPlantMgr_Initialise: RwD3D9CreatePixelShader(IDR_GRASSPS) failed (ok=%d)", (int)ok);
				}else{
					s_grassPSDevice = d3d9device;
				}
			}
		}
	}

	if(!plantTab0 || !plantTab1 ||
	   !SafeReadableSpan((DWORD)(DWORD_PTR)plantTab0, 4*sizeof(RpAtomic*)) ||
	   !SafeReadableSpan((DWORD)(DWORD_PTR)plantTab1, 4*sizeof(RpAtomic*))){
		dbglog("CPlantMgr_Initialise: plant tab pointer NULL/unreadable (plantTab0=%p plantTab1=%p)", plantTab0, plantTab1);
		return ret;
	}
	RpAtomic *atomic;
	int hooked = 0;
	for(int i = 0; i < 4; i++){
		atomic = (*plantTab0)[i];
		if(atomic){
			atomic->renderCallBack = grassRenderCallback;
			hooked++;
		}
		atomic = (*plantTab1)[i];
		if(atomic){
			atomic->renderCallBack = grassRenderCallback;
			hooked++;
		}
	}
	dbglog("CPlantMgr_Initialise: grass callback installed on %d/8 plant atomics (grassPS=%p ps2ModulateGrass=%d dualPassGrass=%d)",
		hooked, grassPixelShader,
		config ? (int)config->ps2ModulateGrass : -1,
		config ? (int)config->dualPassGrass : -1);

	// grassInstancing: port of the source gate only. In the source lineage
	// CGrassInstancer::SetEnabled writes a static bool with ZERO readers, so
	// the key is inert there too; honor it explicitly so it is not silently
	// ignored, but there is nothing to enable in this tree either.
	if(config && config->grassInstancing)
		dbglog("grassInstancing=1 (inert: zero readers in the source lineage)");
	return ret;
}
