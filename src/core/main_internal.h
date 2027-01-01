#pragma once
// Shared declarations for the main.cpp split (main.cpp + main_*.cpp).
// The include block below is the original main.cpp environment, moved here
// so every split TU sees exactly what main.cpp saw. The declarations at the
// bottom close the symbols that cross a TU after the split.
#include "skygfx.h"
#include "main_exports.h"
#include "neo.h"
#include "waterPipe.h"
#include "chars.h"
#include "weather.h"
#include "treeWind.h"  // W7-5a: tree wind hook + tree alpha profile
#include "mirrorPass.h"  // W7: mirror composite hook install
#include "shadowContract.h"  // W1: shadow render-state contract hook install
#include "interior_shadows.h"  // interior/garage shadow light-direction override
#include "shadows.h"  // shadow facade: capability queries (mode authority)
#include "skinNodeHook.h"  // per-material stage-0 invariant on the skin node
#include "ini_parser.hpp"
#include "debugmenu_public.h"
#include "ModuleList.hpp"
#include "diagnostics.h"
#include "crashhandler.h"
#include "postfx.h"
#include "spriteFlushShield.h"
#include "coronaShield.h"
#include "transparency.h"
#include "gta5_mode.h"  // RAGE-9: GTA V pipeline mode stub (PIPELINE_GTA5 / gta5Mode)
#include <injector\hooking.hpp>
#include <stdarg.h>
#include <stdio.h>
#include <math.h>
#include <set>
#include <excpt.h>

// ---- cross-TU functions and globals ----
extern HMODULE dllModule;
extern char asipath[MAX_PATH];
extern volatile int g_allowCrashPassThrough;
extern int32 texdbOffset;
extern int fixShadowDecalBias;
extern int fixShadowNearPlane;
extern bool g_hasMoonLoader;
typedef bool(*UG_EventHook)(void* pData);
extern void (*UG_RegisterEventCallback)(const char *type, UG_EventHook hook);
extern Config configs[10];
extern Config *config;
extern int original_bRadiosity;
extern void *gpCurrentPixelShaderForDefaultCallbacks;
extern void *gpCurrentVertexShaderForDefaultCallbacks;
extern int defaultColourLeftUOffset;
extern int defaultColourRightUOffset;
extern int defaultColourTopVOffset;
extern int defaultColourBottomVOffset;
extern DWORD& TempBufferVerticesStored;
extern DWORD& TempBufferIndicesStored;
extern RwImVertexIndex* TempBufferRenderIndexList;
extern RwIm3DVertex* TempVertexBuffer;
extern CVector2D windPos;
void
setAlphaTestTwoLayer(RwUInt32 rwFunc, int ref);
void
setZWriteTwoLayer(RwBool on);
void
D3D9RenderBlack_DUAL(RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData);
void
D3D9RenderDefault_DUAL(RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData, RwUInt8 flags, RwTexture *texture);
float
clamp(float f, float max);
extern RwRGBAReal &AmbientLightColourForFrame_PedsCarsAndObjects;
extern RwRGBAReal &DirectionalLightColourForFrame;
void FrustumTestSphere_Guard(void);
void FrustumTestBox_Guard(void);
void PSSetCameraConstantD_Guard(void);
int ps2rand();
void
CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect(float x, float y, float z, float a4, float a5, RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, int a10, float a11, RwUInt8 alpha);
extern unsigned pipeRawEpoch(void);
extern bool pipeAlphaRawBlockClean(void);
extern uint32_t RenderScene_A;
extern void RenderReflectionMap_leeds(void);
extern unsigned DepthHook_IntzGeneration(void);
bool
RenderScene_before(void*);
extern void pipeForceAlphaBlock(void);
extern void *overrideIm2dPixelShader;
extern int overrideColorMod;
extern int overrideAlphaMod;
extern void (*RenderEffects_orig)(void);
void
RenderEffects_hook(void);
extern void (*CPostEffects__Render_orig)(void);
void
CPostEffects__Render_hook(void);
extern void PostFX_ProbeCameraRaster(const char *tag);
extern void (*CCoronas__RenderReflections_orig)(void);
void
CCoronas__RenderReflections_hook(void);
extern void (*CCoronas__RenderSunReflection_orig)(void);
void
CCoronas__RenderSunReflection_hook(void);
extern RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);
// cloudRenderFix removed (cloud-system unification: baked in)
extern void (*CClouds__Render_orig)(void);
void
CClouds__Render_hygiene(void);
extern void (*CClouds__RenderBottomFromHeight_orig)(void);
void
CClouds__RenderBottomFromHeight_hygiene(void);
bool
RenderScene_after(void*);
void
RenderScene_hook(void);
extern void (*InitialiseGame)(void);
extern void UI_InstallWndProcGuard(IDirect3DDevice9 *device);
bool SafeReadableSpan(DWORD addr, size_t size);
bool CallSiteOwnedByGameExe(DWORD site, DWORD *outTarget);
bool VerifySiteBytes(DWORD site, const BYTE *expect, size_t count, const char *tag);
void InstallMediaControlNullGuard(void);
void InstallAlreadyRunningNullGuard(void);
void InstallWindowPtrSeed(void);
void InstallWindowStructGuard_746960(void);
void InstallWindowDestroyGuard_748E87(void);
int
InjectDelayedPatches();
