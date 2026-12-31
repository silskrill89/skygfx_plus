#include "skygfx.h"
#include "neo.h"
#include "neo_state.h"

extern int renderingWheel;
InterpolatedFloat CarPipe::fresnel(0.4f);
InterpolatedFloat CarPipe::power(18.0f);
InterpolatedLight CarPipe::diffColor(Color(0.0f, 0.0f, 0.0f, 0.0f));
InterpolatedLight CarPipe::specColor(Color(0.7f, 0.7f, 0.7f, 1.0f));
void *CarPipe::vertexShaderPass1;
void *CarPipe::vertexShaderPass2;
// reflection map
RwTexture *CarPipe::reflectionMask;
RwIm2DVertex CarPipe::screenQuad[4];
RwImVertexIndex CarPipe::screenindices[6] = { 0, 1, 2, 0, 2, 3 };

CarPipe carpipe;

void
neoCarPipeInit(void)
{
	// ONCE is assert-only in Release; make the init idempotent so a second
	// call cannot overwrite/shade the static handles or re-Read reflectionMask
	// (refcount leak) or overwrite the tweak-table settings.
	static bool s_neoCarPipeInitDone = false;
	if(s_neoCarPipeInitDone)
		return;
	s_neoCarPipeInitDone = true;
	ONCE;
	carpipe.Init();
}
//
//
//
CarPipe::CarPipe(void)
{
//	rwPipeline = NULL;
}

void
CarPipe::Init(void)
{
//	CreateRwPipeline();
//	SetRenderCallback(RenderCallback);
	CreateShaders();
	LoadTweakingTable();
	// RwTextureRead increments the TXD texture refcount; read once (a repeat
	// call would leak a reference). Released by engine/OS at process detach
	// (no RW calls at DLL_PROCESS_DETACH per detach policy).
	if(reflectionMask == NULL){
		reflectionMask = RwTextureRead("CarReflectionMask", NULL);
		if(reflectionMask == NULL)
			dbglog("[NeoCar] WARNING: CarReflectionMask not found in current TXD (env mask skipped)");
	}
	// some camera begin/end stuff in barroads with the rw cam
//	Nop(0x553C68, 0x553C9F-0x553C68);
//	Nop(0x553CA4, 3);
//	Nop(0x553CCA, 0x553CF4-0x553CCA);
}

// ---- Neo vehicle VS ownership / device-recreate seam ----------------------
// vertexShaderPass1/2 are COM D3D9 vertex-shader objects created outside the
// pipeline_shaders.cpp owned table (pipeline hardening lane residual note).
// They must obey the same contract:
//   - never call RwD3D9CreateVertexShader without a live device (0x7FAC60
//     derefs d3d9device -> AV on a NULL device),
//   - Release (COM) before overwriting/recreating (a plain re-create leaked
//     the old handle),
//   - drop + reload on a device re-create (pointer change, or a NULL-device
//     window between two equal pointers), and drop on device Reset so a later
//     device re-create can never inherit stale handles.
static IDirect3DDevice9 *s_neoShaderDevice = NULL;
static bool s_neoShaderDeviceLost = false;
static bool s_neoShaderNeedsCreate = true;
static bool s_neoShaderInEnsure = false;

static void
NeoCarPipeReleaseVertexShaders(void)
{
	if(CarPipe::vertexShaderPass1){
		((IDirect3DVertexShader9*)CarPipe::vertexShaderPass1)->Release();
		CarPipe::vertexShaderPass1 = NULL;
	}
	if(CarPipe::vertexShaderPass2){
		((IDirect3DVertexShader9*)CarPipe::vertexShaderPass2)->Release();
		CarPipe::vertexShaderPass2 = NULL;
	}
}

static void
NeoCarPipeCreateVertexShaders(void)
{
	HRSRC resource;
	RwUInt32 *shader;
	RwBool ok;

	// RwD3D9CreateVertexShader (0x7FAC60) derefs d3d9device. Leave both
	// handles NULL and retry when a device appears, same contract as makeVS().
	if(d3d9device == NULL){
		if(dbglog_first("neocar_nodev"))
			dbglog("  WARNING: CarPipe::CreateShaders: no D3D9 device - shader handles left NULL (will retry)");
		s_neoShaderNeedsCreate = true;
		return;
	}

	// Mirror makeVS() in pipelinecommon.cpp: Release builds compile
	// assert() out, so every FindResource/LoadResource/CreateVertexShader
	// result is checked and logged instead.
	resource = FindResource(dllModule, MAKEINTRESOURCE(IDR_NEOVEHICLEONEVS), RT_RCDATA);
	if(resource == NULL){
		dbglog("  CarPipe::CreateShaders: FindResource(NEOVEHICLEONEVS) FAILED");
	}else{
		shader = (RwUInt32*)LoadResource(dllModule, resource);
		if(shader == NULL){
			dbglog("  CarPipe::CreateShaders: LoadResource(NEOVEHICLEONEVS) FAILED");
		}else{
			ok = RwD3D9CreateVertexShader(shader, &CarPipe::vertexShaderPass1);
			FreeResource(shader);
			if(!ok){
				CarPipe::vertexShaderPass1 = NULL;
				dbglog("  WARNING: CarPipe::CreateShaders: CreateVertexShader pass1 FAILED (handle left NULL)");
			}
		}
	}

	resource = FindResource(dllModule, MAKEINTRESOURCE(IDR_NEOVEHICLETWOVS), RT_RCDATA);
	if(resource == NULL){
		dbglog("  CarPipe::CreateShaders: FindResource(NEOVEHICLETWOVS) FAILED");
		return;
	}
	shader = (RwUInt32*)LoadResource(dllModule, resource);
	if(shader == NULL){
		dbglog("  CarPipe::CreateShaders: LoadResource(NEOVEHICLETWOVS) FAILED");
		return;
	}
	ok = RwD3D9CreateVertexShader(shader, &CarPipe::vertexShaderPass2);
	FreeResource(shader);
	if(!ok){
		CarPipe::vertexShaderPass2 = NULL;
		dbglog("  WARNING: CarPipe::CreateShaders: CreateVertexShader pass2 FAILED (handle left NULL)");
	}
}

static void
EnsureNeoCarShaderDevice(void)
{
	if(s_neoShaderInEnsure)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	if(dev == NULL){
		// Observed a lost-device window: remember it so an address-reused
		// device re-creation still drops the stale COM handles.
		if(s_neoShaderDevice != NULL)
			s_neoShaderDeviceLost = true;
		return;
	}
	if(s_neoShaderDevice == NULL){
		s_neoShaderDevice = dev;	// first adoption / post-Reset adoption
	}else if(dev != s_neoShaderDevice || s_neoShaderDeviceLost){
		s_neoShaderDevice = dev;
		s_neoShaderDeviceLost = false;
		s_neoShaderNeedsCreate = true;
		NeoCarPipeReleaseVertexShaders();
		dbglog("[NeoCar] device re-created - releasing and reloading Neo vehicle VS");
	}
	if(s_neoShaderNeedsCreate){
		s_neoShaderNeedsCreate = false;
		if(CarPipe::vertexShaderPass1 || CarPipe::vertexShaderPass2)
			NeoCarPipeReleaseVertexShaders();
		s_neoShaderInEnsure = true;
		NeoCarPipeCreateVertexShaders();
		s_neoShaderInEnsure = false;
	}
}

// Device Reset seam (called from ReleaseNeoCarPipeResources via postfx
// OnDeviceReset, BEFORE IDirect3DDevice9::Reset). VS objects survive a Reset
// on the same device, but dropping them here (same policy as FxResetShaderLatches)
// guarantees a later device re-creation can never inherit stale handles; the
// next RenderCallback reloads through EnsureNeoCarShaderDevice.
void
NeoCarPipeReleaseDeviceShaders(void)
{
	s_neoShaderDevice = NULL;
	s_neoShaderDeviceLost = false;
	s_neoShaderNeedsCreate = true;
	NeoCarPipeReleaseVertexShaders();
}

void
CarPipe::CreateShaders(void)
{
	EnsureNeoCarShaderDevice();
}

void
CarPipe::LoadTweakingTable(void)
{
	char *path;
	FILE *dat;
	path = getpath("neo\\carTweakingTable.dat");
	if(path == NULL){
		if(dbglog_throttle("neocar_table"))
			dbglog("[NeoCar] tweak table neo\\carTweakingTable.dat not found - defaults kept, iCanHasNeoCar untouched");
		return;
	}
	dat = fopen(path, "r");
	// getpath() already fopen/fclose'd the file once; a failure here (race,
	// sharing/permission) used to hand NULL to neoReadWeatherTimeBlock's
	// getc() and to fclose() -> AV at init. Bail with the defaults instead.
	if(dat == NULL){
		if(dbglog_throttle("neocar_table"))
			dbglog("[NeoCar] tweak table fopen failed (%s) - defaults kept, iCanHasNeoCar untouched", path);
		return;
	}
	neoReadWeatherTimeBlock(dat, &fresnel);
	neoReadWeatherTimeBlock(dat, &power);
	neoReadWeatherTimeBlock(dat, &diffColor);
	neoReadWeatherTimeBlock(dat, &specColor);
	fclose(dat);
	iCanHasNeoCar = 1;
	if(dbglog_throttle("neocar_table"))
		dbglog("[NeoCar] tweak table loaded (%s): iCanHasNeoCar=1 pass1VS=%p pass2VS=%p",
			path, vertexShaderPass1, vertexShaderPass2);
}
void
CarPipe::RenderCallback(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
//		{
//			static bool keystate = false;
//			if(GetAsyncKeyState(VK_F7) & 0x8000){
//				if(!keystate){
//					keystate = true;
//					LoadTweakingTable();
//				}
//			}else
//				keystate = false;
//		}
	if(!iCanHasNeoCar)
		return;
	// Direct-registration guard (pipelinecommon/Switch already checks these).
	if(!repEntry || !object || !config)
		return;

	// Drop/reload the Neo vehicle VS handles if the D3D9 device was re-created
	// since they were created (same seam as EnsureShaderDeviceCurrent).
	EnsureNeoCarShaderDevice();

	// Belt-and-braces: vehiclePipe Switch already guards cull; this
	// covers any direct registration of this callback. Safe to nest.
	RwUInt32 savedCull = pipeEnterCullMode();

	// Same three-layer snapshot discipline as SpecularPass (carSpecSave3L):
	// fog/zwrite used to be saved/restored through layer 1 only. The whole
	// six-state set is snapshotted so the callback boundary stays coherent
	// even when SpecularPass is skipped (renderingWheel).
	CarSpecState3L spec;
	carSpecSave3L(&spec);

	_rwD3D9EnableClippingIfNeeded(object, type);

	RxD3D9ResEntryHeader *header = (RxD3D9ResEntryHeader*)&repEntry[1];
	if(dbglog_throttle("neocar_cb"))
		dbglog("[NeoCar] cb: pass1VS=%p pass2VS=%p wheel=%d meshes=%u",
			vertexShaderPass1, vertexShaderPass2, renderingWheel, (unsigned)header->numMeshes);
	ShaderSetup((RpAtomic*)object);

	if(header->indexBuffer != NULL)
		RwD3D9SetIndices(header->indexBuffer);
	_rwD3D9SetStreams(header->vertexStream, header->useOffsets);
	RwD3D9SetVertexDeclaration(header->vertexDeclaration);

	RwD3D9SetPixelShader(NULL);

	DiffusePass(header, (RpAtomic*)object);
	if(!renderingWheel)
		SpecularPass(header, (RpAtomic*)object);
	RwD3D9SetTexture(NULL, 1);
	RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	RwD3D9SetTexture(NULL, 2);
	RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	// Stage 3 parity with vehiclePipe_cleanup() and the tail contract noted
	// in neo_render.cpp ("RwD3D9SetTexture(NULL, 1..3)"): DiffusePass disables
	// stage 3 ops and the old tail stopped at stage 2, so on the wheel path
	// (SpecularPass skipped) stage 3 was never unbound.
	RwD3D9SetTexture(NULL, 3);
	RwD3D9SetTextureStageState(3, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(3, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	// Unbind the Neo pass VS/PS like vehiclePipe_cleanup(): the callback used
	// to leave vertexShaderPass1/2 bound on the device after the last mesh.
	RwD3D9SetVertexShader(NULL);
	RwD3D9SetPixelShader(NULL);

	carSpecRestore3L(&spec);
	pipeExitCullMode(savedCull);
}
