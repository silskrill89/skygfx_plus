// Normal map integration for skygfx
// Based on DK22Pac's Normal Map Plugin for GTA SA
// Recreates the plugin's functionality built into skygfx

#include "skygfx.h"
#include "MemoryMgr.h"
#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <d3d9.h>
#include <rwcore.h>
#include <rpworld.h>
#include <rpnormmap.h>

// gta.h (pulled in via skygfx.h) defines `RwEngineInstance` as a macro over
// the game's global. rpnormmap.lib is linked against the real
// `RwEngineInstance` symbol provided by normmap_stubs.cpp, so leaving the
// macro in place would silently redirect the assignment in
// normalmap_tryAttach() and leave the plugin's engine pointer NULL.
// Drop the macro so we set the symbol the plugin actually reads.
#ifdef RwEngineInstance
#undef RwEngineInstance
#endif

// rpnormmap.lib references two RW globals. Both resolve to the forwarders in
// normmap_stubs.cpp; they MUST be pointed at the game's real engine + device
// before the plugin attaches and before any normalmap rendering (DK22Pac does
// the same). Declare them with ONE type - the pointer type the RW headers use
// (ST4 #13; the legacy normalmap_plugin.cpp declared int and is not compiled):
//   rwplcore.h: extern void *RwEngineInstance;
//   rwcore.h:   extern LPDIRECT3DDEVICE9 _RwD3DDevice;  (inside #ifdef _D3D9_H_)
// _RwD3DDevice is declared explicitly because skygfx.h includes rwcore.h
// BEFORE <d3d9.h>, so _D3D9_H_ is not defined yet and rwcore.h's include guard
// stops this file's later <rwcore.h> include from re-processing it.
extern "C" {
    extern void *RwEngineInstance;
    extern LPDIRECT3DDEVICE9 _RwD3DDevice;
}

// Game function wrappers (by address, since we don't link game symbols)
static RpGeometry *(__cdecl *game_RpAtomicGetGeometry)(void *atomic) = (RpGeometry *(__cdecl*)(void *))0x749AB0;
static int(__cdecl *game_GetPipelineID)(void *atomic) = (int(__cdecl*)(void *))0x72FC40;
static int(__cdecl *game_RpMatFXAtomicQueryEffects)(void *atomic) = (int(__cdecl*)(void *))0x811C30;
static int(__cdecl *game_RpMatFXMaterialGetEffects)(void *material) = (int(__cdecl*)(void *))0x812140;
static void(__cdecl *game_RpGeometryForAllMaterials)(void *geom, void *cb, void *data) = (void(__cdecl*)(void *, void *, void *))0x74C790;

// Pipeline IDs: RSPIPE_PC_CustomBuilding_PipeID / RSPIPE_PC_CustomBuildingDN_PipeID
// come from the RockstarPipelineIDs enum in gta.h (0x53F2009C / 0x53F20098).
// The old local macros had those two values swapped and shadowed the enum.

// Game globals
#define gfNightState (*(float *)0x8D12C0)
#define numExtraDirectionalLights (*(int *)0xC88708)
#define extraDirectionalLights ((RpLight **)0xC886F0)
#define extraDirectionalLightIntensities ((float *)0xC8867C)
#define VectorToSun ((RwV3d *)0xB7CA50)
#define CurrentTimecycValue (*(unsigned int *)0xB79FD0)
#define AmbientR ((float)*(unsigned __int16 *)0xB7C4D0 / 255.0f)
#define AmbientG ((float)*(unsigned __int16 *)0xB7C4D2 / 255.0f)
#define AmbientB ((float)*(unsigned __int16 *)0xB7C4D4 / 255.0f)

// Normal map globals
RxPipeline *gNormalMapAtomicPipelines[2] = {NULL, NULL};
static RpLight *gDirectionalLight = NULL;
static RwRGBAReal gAmbClr;

// Settings
static RwRGBAReal ambientMult = {1.0f, 1.0f, 1.0f, 0.0f};
static RwRGBAReal directionalMult = {0.5f, 0.5f, 0.5f, 0.0f};
static unsigned int useSunColors = 1;
static float sunColorsContribution = 0.3f;
static float moonIntensity = 0.2f;

// Game function wrappers for light/frame
#define rpLIGHTDIRECTIONAL 1
static RpLight *(__cdecl *game_RpLightCreate)(int type) = (RpLight *(__cdecl*)(int))0x752110;
static void(__cdecl *game_RpLightDestroy)(RpLight *light) = (void(__cdecl*)(RpLight *))0x7520D0;
static void(__cdecl *game_RpLightSetColor)(void *light, RwRGBAReal *color) = (void(__cdecl*)(void *, RwRGBAReal *))0x751A90;
static void(__cdecl *game_RpLightSetRadius)(void *light, float r) = (void(__cdecl*)(void *, float))0x751A70;
static RwFrame *(__cdecl *game_RwFrameCreate)() = (RwFrame *(__cdecl*)())0x7F0410;
static void(__cdecl *game_RwFrameDestroy)(void *frame) = (void(__cdecl*)(void *))0x7F05A0;
static void(__cdecl *game_RwObjectHasFrameSetFrame)(void *obj, void *frame) = (void(__cdecl*)(void *, void *))0x804EF0;
static void(__cdecl *game_RwFrameUpdateObjects)(void *frame) = (void(__cdecl*)(void *))0x7F0910;

static RpLight *GetAmbientLight() { return *(RpLight **)0xC886E8; }

// Helper: get light flags (RwObject.flags at offset 2)
static unsigned char &LightFlags(RpLight *light) { return ((unsigned char *)light)[2]; }
// Helper: get light parent frame (RwObject.parent at offset 4)
static void *&LightParent(RpLight *light) { return *(void **)((unsigned char *)light + 4); }

// ===== CustomPipeAtomicSetup (replaces 0x5DA610) =====

static RpMaterial *MaterialHasDefaultMatFXEffect_cb(RpMaterial *material, int *hasDefaultEffect)
{
    if(material == NULL || hasDefaultEffect == NULL)
        return material;
    int effect = game_RpMatFXMaterialGetEffects(material);
    if(effect)
    {
        if(effect == 2)
        {
            // The env-map plugin offset is -1/0 before the game's plugin is
            // attached; reading through it would inspect the RpMaterial header.
            int matfx_offset = *(int *)0x8D12C4;
            if(matfx_offset > 0 && *(int *)((int)material + matfx_offset))
                return material;
        }
        *hasDefaultEffect = 1;
        return NULL;
    }
    return material;
}

// 0x5DA610 prologue in GTA SA v1.0 US:
//   56              push esi
//   8B 74 24 08     mov  esi, [esp+8]
//   8B 46 18        mov  eax, [esi+18h]
//   6A 00           push 0
//   E9 xx xx xx xx  jmp 0x401B0C   ; obfuscated thunk, ends with jmp 0x5DA61F
// The first 10 bytes are complete instructions; the trailing jmp is relative
// and must be re-emitted against the trampoline address. The thunk is needed:
// it rotates a hidden value into the callback slot read by 0x5DA61F, so the
// trampoline jumps to the thunk (not directly to 0x5DA61F). The mid-body
// patches (0x5DADB7 fixSeed, 0x5DAE61 saveIntensity, 0x5DAEC8
// setTextureAndColor) all live later in the original body and therefore still
// run when the trampoline re-enters it.
static const int kCustomPipeCopied = 10;   // bytes before the relative jmp
static const int kCustomPipePrologueLen = 15; // copied bytes + jmp
static const BYTE kCustomPipeHead[kCustomPipeCopied] =
    {0x56, 0x8B, 0x74, 0x24, 0x08, 0x8B, 0x46, 0x18, 0x6A, 0x00};
static BYTE *s_customPipeTrampoline = NULL;

static RpAtomic *__cdecl CustomPipeAtomicSetup_hook(RpAtomic *atomic)
{
    if(atomic == NULL)
        return NULL;
    if(gNormalMapAtomicPipelines[0] && atomic->pipeline == gNormalMapAtomicPipelines[0])
        return atomic;
    if(gNormalMapAtomicPipelines[1] && atomic->pipeline == gNormalMapAtomicPipelines[1])
        return atomic;

    if(atomic->geometry && game_RpMatFXAtomicQueryEffects(atomic))
    {
        int hasDefaultEffect = 0;
        game_RpGeometryForAllMaterials(atomic->geometry, (void *)MaterialHasDefaultMatFXEffect_cb, &hasDefaultEffect);
        if(hasDefaultEffect)
            return atomic;
    }

    if(s_customPipeTrampoline == NULL)
        return atomic;

    // Run the COMPLETE original body through the trampoline. The trampoline
    // executes the stolen prologue and then falls through the thunk into
    // 0x5DA61F, so every later patch in the function still applies.
    return ((RpAtomic *(__cdecl *)(RpAtomic *))s_customPipeTrampoline)(atomic);
}

static void normalmap_installCustomPipeHook()
{
    if(s_customPipeTrampoline)
        return;

    if(memcmp((const void *)0x5DA610, kCustomPipeHead, kCustomPipeCopied) != 0
       || *(const BYTE *)(0x5DA610 + kCustomPipeCopied) != 0xE9)
    {
        dbglog("normalmap: 0x5DA610 prologue mismatch - trampoline hook NOT installed");
        return;
    }

    // Absolute target of the original relative jmp (the obfuscated thunk).
    intptr_t thunk = (intptr_t)0x5DA610 + kCustomPipePrologueLen
                     + *(int32_t *)(0x5DA610 + kCustomPipeCopied + 1);

    BYTE *tramp = (BYTE *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if(!tramp)
    {
        dbglog("normalmap: VirtualAlloc for 0x5DA610 trampoline FAILED - hook NOT installed");
        return;
    }
    memcpy(tramp, (const void *)0x5DA610, kCustomPipeCopied);
    // 32-bit build: rel32 wraps, so any trampoline address reaches the thunk.
    tramp[kCustomPipeCopied] = 0xE9;
    *(int32_t *)(tramp + kCustomPipeCopied + 1) =
        (int32_t)(thunk - ((intptr_t)tramp + kCustomPipePrologueLen));
    FlushInstructionCache(GetCurrentProcess(), tramp, kCustomPipePrologueLen);

    InjectHook(0x5DA610, CustomPipeAtomicSetup_hook, PATCH_JUMP);
    // InjectHook returns void and silently skips rejected/unprotected sites.
    // Confirm the jump landed before keeping the RWX trampoline allocated;
    // otherwise release it so a failed hook cannot leak 32 bytes for the
    // lifetime of the process.
    bool installed = *(const BYTE *)0x5DA610 == 0xE9 &&
        (intptr_t)0x5DA610 + 5 + *(const int32_t *)(0x5DA610 + 1) == (intptr_t)&CustomPipeAtomicSetup_hook;
    if(!installed)
    {
        dbglog("normalmap: InjectHook 0x5DA610 FAILED - trampoline released");
        VirtualFree(tramp, 0, MEM_RELEASE);
        return;
    }
    s_customPipeTrampoline = tramp;
    dbglog("normalmap: 0x5DA610 hooked via trampoline %p (thunk=%p)", s_customPipeTrampoline, (void *)thunk);
}

// ===== IsCBPCPipelineAttached (0x5D7F40, chained) =====

extern int explicitBuildingPipe;

typedef int(__cdecl *PipelinePredicateFn)(RpAtomic *);
static PipelinePredicateFn s_prevCBPipeline = NULL;

static int __cdecl IsCBPCPipelineAttached_hook(RpAtomic *atomic)
{
    if(atomic == NULL)
        return 0;
    // Normal-map predicate: atomics already owned by a normal-map pipeline
    // (or carrying a default MatFX effect) are never building-pipe atomics.
    if(gNormalMapAtomicPipelines[0] && atomic->pipeline == gNormalMapAtomicPipelines[0])
        return 0;
    if(gNormalMapAtomicPipelines[1] && atomic->pipeline == gNormalMapAtomicPipelines[1])
        return 0;

    if(atomic->geometry && game_RpMatFXAtomicQueryEffects(atomic))
    {
        int hasDefaultEffect = 0;
        game_RpGeometryForAllMaterials(atomic->geometry, (void *)MaterialHasDefaultMatFXEffect_cb, &hasDefaultEffect);
        if(hasDefaultEffect)
            return 0;
    }

    // Building-pipe predicate: call the hook that was at 0x5D7F40 before us
    // (buildingPipe.cpp's CCustomBuildingRenderer__IsCBPCPipelineAttached).
    if(s_prevCBPipeline)
        return s_prevCBPipeline(atomic);

    // No prior hook: reproduce the original game predicate.
    int pipelineId = game_GetPipelineID(atomic);
    void *geom = game_RpAtomicGetGeometry(atomic);
    return pipelineId == RSPIPE_PC_CustomBuildingDN_PipeID || pipelineId == RSPIPE_PC_CustomBuilding_PipeID ||
           (geom != NULL && ((int(__cdecl *)(void *))0x5D6E90)(geom) && ((RpGeometry *)geom)->preLitLum);
}

// Chain instead of clobbering: read the E9 already at the site, remember its
// target, then patch over it. Same pattern as chars_InstallPedContract().
static void normalmap_installCBPipelineChain()
{
    BYTE *hook = (BYTE *)0x5D7F40;
    if(hook[0] == 0xE9)
    {
        intptr_t target = (intptr_t)hook + 5 + *(int32_t *)(hook + 1);
        if(target == (intptr_t)&IsCBPCPipelineAttached_hook)
        {
            dbglog("normalmap: 0x5D7F40 already chained to us");
            return;
        }
        if(target != 0 && target != (intptr_t)hook)
        {
            s_prevCBPipeline = (PipelinePredicateFn)target;
            dbglog("normalmap: 0x5D7F40 chaining (prev target=%p)", (void *)target);
        }
    }
    else
    {
        dbglog("normalmap: 0x5D7F40 has no prior E9 hook - using built-in game predicate");
    }
    InjectHook(0x5D7F40, IsCBPCPipelineAttached_hook, PATCH_JUMP);
    if(*(const BYTE *)0x5D7F40 != 0xE9 ||
       (intptr_t)0x5D7F40 + 5 + *(const int32_t *)(0x5D7F40 + 1) != (intptr_t)&IsCBPCPipelineAttached_hook)
    {
        s_prevCBPipeline = NULL;
        dbglog("normalmap: InjectHook 0x5D7F40 FAILED - predicate left unchanged");
    }
}

// ===== IsCCPCPipelineAttached (replaces 0x5D5B80) =====

static PipelinePredicateFn s_prevCCPCPipeline = NULL;

static int __cdecl IsCCPCPipelineAttached_hook(RpAtomic *atomic)
{
    if(atomic == NULL)
        return 0;
    if(gNormalMapAtomicPipelines[0] && atomic->pipeline == gNormalMapAtomicPipelines[0])
        return 0;
    if(gNormalMapAtomicPipelines[1] && atomic->pipeline == gNormalMapAtomicPipelines[1])
        return 0;

    if(atomic->geometry && game_RpMatFXAtomicQueryEffects(atomic))
    {
        int hasDefaultEffect = 0;
        game_RpGeometryForAllMaterials(atomic->geometry, (void *)MaterialHasDefaultMatFXEffect_cb, &hasDefaultEffect);
        if(hasDefaultEffect)
            return 0;
    }

    // Chain onto any hook installed before us (same pattern as 0x5D7F40).
    if(s_prevCCPCPipeline)
        return s_prevCCPCPipeline(atomic);

    return game_GetPipelineID(atomic) == 0x53F2009A;
}

static void normalmap_installCCPCPipelineChain()
{
    BYTE *hook = (BYTE *)0x5D5B80;
    if(hook[0] == 0xE9)
    {
        intptr_t target = (intptr_t)hook + 5 + *(int32_t *)(hook + 1);
        if(target == (intptr_t)&IsCCPCPipelineAttached_hook)
        {
            dbglog("normalmap: 0x5D5B80 already chained to us");
            return;
        }
        if(target != 0 && target != (intptr_t)hook)
        {
            s_prevCCPCPipeline = (PipelinePredicateFn)target;
            dbglog("normalmap: 0x5D5B80 chaining (prev target=%p)", (void *)target);
        }
    }
    else
    {
        dbglog("normalmap: 0x5D5B80 has no prior E9 hook - using built-in game predicate");
    }
    InjectHook(0x5D5B80, IsCCPCPipelineAttached_hook, PATCH_JUMP);
    if(*(const BYTE *)0x5D5B80 != 0xE9 ||
       (intptr_t)0x5D5B80 + 5 + *(const int32_t *)(0x5D5B80 + 1) != (intptr_t)&IsCCPCPipelineAttached_hook)
    {
        s_prevCCPCPipeline = NULL;
        dbglog("normalmap: InjectHook 0x5D5B80 FAILED - predicate left unchanged");
    }
}

// ===== Lighting =====

static void CreateLight()
{
    gDirectionalLight = game_RpLightCreate(rpLIGHTDIRECTIONAL);
    if(gDirectionalLight)
    {
        RwRGBAReal color = {1.0f, 1.0f, 1.0f, 0.0f};
        LightFlags(gDirectionalLight) = 0;
        game_RpLightSetColor(gDirectionalLight, &color);
        game_RpLightSetRadius(gDirectionalLight, 2.0f);
        RwFrame *frame = game_RwFrameCreate();
        if(frame)
            // RwObjectHasFrameSetFrame takes the RwObjectHasFrame (the light itself,
            // RwObject at offset 0), NOT light+4 (RwObject.parent).
            game_RwObjectHasFrameSetFrame((void *)gDirectionalLight, frame);
        else
        {
            game_RpLightDestroy(gDirectionalLight);
            gDirectionalLight = NULL;
        }
    }
}

static void DestroyLight()
{
    if(gDirectionalLight)
    {
        void *&parent = LightParent(gDirectionalLight);
        if(parent)
            game_RwFrameDestroy(parent);
        game_RpLightDestroy(gDirectionalLight);
        gDirectionalLight = NULL;
    }
}

static void SetupDirectionalLight()
{
    if(!gDirectionalLight)
        return;

    LightFlags(gDirectionalLight) = 1;

    if(numExtraDirectionalLights > 0)
    {
        float bestIntensity = 0.0f;
        RpLight *best = extraDirectionalLights[0];
        for(int i = 0; i < numExtraDirectionalLights; i++)
        {
            if(extraDirectionalLightIntensities[i] > bestIntensity)
            {
                bestIntensity = extraDirectionalLightIntensities[i];
                best = extraDirectionalLights[i];
            }
        }
        game_RpLightSetColor(gDirectionalLight, &best->color);
        void *ourFrame = LightParent(gDirectionalLight);
        void *theirFrame = LightParent(best);
        if(ourFrame && theirFrame)
            // RwFrame.modelling is at +0x10 (RwObject + RwLLLink precede it),
            // not +0x8; use the real field.
            memcpy(&((RwFrame *)ourFrame)->modelling, &((RwFrame *)theirFrame)->modelling, sizeof(RwMatrix));
    }
    else
    {
        if(gfNightState <= 0.99f)
        {
            float dayState = 1.0f - gfNightState;
            if(useSunColors)
            {
                RwRGBAReal color;
                color.red = dayState * (AmbientR * sunColorsContribution + directionalMult.red * (1.0f - sunColorsContribution));
                color.green = dayState * (AmbientG * sunColorsContribution + directionalMult.green * (1.0f - sunColorsContribution));
                color.blue = dayState * (AmbientB * sunColorsContribution + directionalMult.blue * (1.0f - sunColorsContribution));
                game_RpLightSetColor(gDirectionalLight, &color);
            }
            else
            {
                RwRGBAReal color = {directionalMult.red * dayState, directionalMult.green * dayState, directionalMult.blue * dayState, 1.0f};
                game_RpLightSetColor(gDirectionalLight, &color);
            }
            void *ourFrame = LightParent(gDirectionalLight);
            if(ourFrame)
            {
                RwMatrix *ltm = &((RwFrame *)ourFrame)->modelling;
                // m_VectorToSun is CVector[16] at 0xB7CA50; the game and
                // GetSunDirection mask the timecyc index with 0xF.
                unsigned int tc = CurrentTimecycValue & 15u;
                ltm->at.x = -VectorToSun[tc].x;
                ltm->at.y = -VectorToSun[tc].y;
                ltm->at.z = -VectorToSun[tc].z;
            }
        }
        else
        {
            float value = directionalMult.red * gfNightState * moonIntensity;
            RwRGBAReal color = {value, value, value, 1.0f};
            game_RpLightSetColor(gDirectionalLight, &color);
            void *ourFrame = LightParent(gDirectionalLight);
            if(ourFrame)
            {
                RwMatrix *ltm = &((RwFrame *)ourFrame)->modelling;
                ltm->at.x = 0.0f;
                ltm->at.y = 0.98893635f;
                ltm->at.z = -0.14834045f;
            }
        }
    }
    void *ourFrame = LightParent(gDirectionalLight);
    if(ourFrame)
        game_RwFrameUpdateObjects(ourFrame);
}

static void UnsetDirectionalLight()
{
    if(gDirectionalLight)
        LightFlags(gDirectionalLight) = 0;
}

static void SetupAmbientLight()
{
    RpLight *ambient = GetAmbientLight();
    if(!ambient)
        return;
    gAmbClr = ambient->color;
    RwRGBAReal clr = {gAmbClr.red * ambientMult.red, gAmbClr.green * ambientMult.green, gAmbClr.blue * ambientMult.blue, 1.0f};
    game_RpLightSetColor(ambient, &clr);
}

static void UnsetAmbientLight()
{
    RpLight *ambient = GetAmbientLight();
    if(ambient)
        game_RpLightSetColor(ambient, &gAmbClr);
}

// ===== Init / Shutdown =====

static bool normalmapInitialized = false;

// RpNormMapPluginAttach() registers engine/world/atomic/material plugins one
// by one and returns FALSE on the first registration that fails. RenderWare
// has no plugin-unregister API, so a failed attach leaves those registrations
// behind. This function is polled every frame from RenderScene_hook, so
// retrying after a failure stacks more registrations, shifts plugin offsets
// and corrupts memory (the 0x7ECABB crash class). ONE failure is permanent.
static bool s_attachLatched = false;

// Set once the 0x53D903 plugin-attach call has run. Plugin offsets MUST be
// registered before assets load (AN6 #2): attaching later from the per-frame
// RenderScene poll would register them after objects already exist and corrupt
// memory, so normalmap_tryAttach() refuses to run before this point and latches
// off when the engine/device are still unavailable after it.
static bool s_attachPointReached = false;

// Chained target of the 0x53D903 call. main.cpp also intercepts that call site
// with myPluginAttach(); whichever module installs second chains onto the
// first, so both run.
static int(__cdecl *s_prevPipelinePluginAttach)(void) = NULL;
static bool s_attachHookInstalled = false;

static int __cdecl normalmap_pluginAttachHook(void)
{
    // Run the game's attach chain first: the pre-flight below reads the
    // env-map plugin offsets those calls register.
    int result = s_prevPipelinePluginAttach ? s_prevPipelinePluginAttach() : 1;
    s_attachPointReached = true;
    normalmap_tryAttach();
    // The one legal attach window closes here even when normal maps were
    // disabled in config or the attempt failed: the per-frame poll from
    // RenderScene must never attach after assets load (e.g. after toggling
    // normalMapEnable in the menu), since late plugin registration corrupts
    // memory (AN6 #2).
    s_attachLatched = true;
    return result;
}

// Pre-flight for RpNormMapPluginAttach(), run BEFORE it registers anything.
// It registers plugins on several RW object types and then builds its D3D9
// pipelines; if any step fails halfway the registrations cannot be rolled
// back. Check the dependencies we can query up front so a doomed attach is
// never started: the device must expose the texture stages / shader model the
// normal-map pipelines sample, and the game's env-map material/atomic plugin
// data (read by the hooks installed after a successful attach) must exist.
// Returns NULL when ready, otherwise the reason.
static const char *normalmapPreflight(LPDIRECT3DDEVICE9 device)
{
    D3DCAPS9 caps;
    if(FAILED(device->GetDeviceCaps(&caps)))
        return "GetDeviceCaps failed";
    if(caps.VertexShaderVersion < D3DVS_VERSION(2, 0))
        return "no vertex shader 2.0";
    if(caps.PixelShaderVersion < D3DPS_VERSION(2, 0))
        return "no pixel shader 2.0";
    if(caps.MaxTextureBlendStages < 4 || caps.MaxSimultaneousTextures < 4)
        return "fewer than 4 texture stages";
    if(CCustomCarEnvMapPipeline__ms_envMapPluginOffset <= 0)
        return "env map material plugin missing";
    if(CCustomCarEnvMapPipeline__ms_envMapAtmPluginOffset <= 0)
        return "env map atomic plugin missing";
    return NULL;
}

void normalmap_tryAttach()
{
    if(normalmapInitialized || s_attachLatched)
        return;

    // Skip if normalmaps disabled in config. normalMapEnable is the Config
    // field main.cpp reads (readIni) and writes (saveConfigTo); the old
    // enableNormalMaps ini key is not part of the config system.
    if(!config->normalMapEnable)
        return;

    // AN6 #2: attach ONLY from the 0x53D903 interception point, before assets
    // load. RenderScene_hook still calls this every frame, but registering the
    // plugin offsets after objects already exist corrupts memory, so a late
    // attempt must never attach.
    if(!s_attachPointReached)
        return;

    // The RW engine AND the D3D9 device must be fully initialized before the
    // plugin can attach. Both are by the time 0x53D903 runs; if they are not,
    // the window has passed and a retry from the render loop would be too late.
    int engine = *(int *)0xC97B24;
    LPDIRECT3DDEVICE9 device = *(LPDIRECT3DDEVICE9 *)0xC97C28;
    if(!engine || !device)
    {
        s_attachLatched = true;
        dbglog("normalmap: engine/device not ready at the 0x53D903 attach point - "
               "DISABLING normal maps for this session (a late attach corrupts memory)");
        return;
    }

    // Pre-flight must pass before the first registration is attempted.
    const char *missing = normalmapPreflight(device);
    if(missing)
    {
        s_attachLatched = true;
        dbglog("normalmap: pre-flight FAILED (%s) - DISABLING normal maps for this session "
               "(no plugin registrations were made)", missing);
        return;
    }

    // Point rpnormmap.lib's stub engine globals at the game's real values only
    // once preflight passed (RwEngineInstance here is the real symbol, not
    // gta.h's macro - see the #undef at the top of this file). On a disabled
    // path the forwarders stay NULL instead of holding engine/device pointers.
    RwEngineInstance = (void *)engine;
    _RwD3DDevice = device;

    dbglog("normalmap: deferred attach attempt - engine=%08X device=%08X", engine, (unsigned int)device);
    if(!RpNormMapPluginAttach())
    {
        // Surface the RenderWare error set by the failing registration so a
        // future log pinpoints which plugin registration went wrong.
        RwError err = {0, 0};
        RwErrorGet(&err);
        dbglog("normalmap: last RW error pluginID=%08X errorCode=%d", (unsigned)err.pluginID, (int)err.errorCode);

        // Latch immediately: this failed attach already registered some
        // plugins and they cannot be unregistered.
        s_attachLatched = true;
        dbglog("normalmap: RpNormMapPluginAttach FAILED - DISABLING normal maps for this session "
               "(partial plugin registrations cannot be undone; restart the game to retry, "
               "or set normalMapEnable=0 to skip this path)");
        return;
    }
    dbglog("normalmap: RpNormMapPluginAttach OK (deferred)");

    gHasExternalNormalMapPlugin = true;

    CreateLight();
    dbglog("normalmap: light created");

    // Capture pipelines created by rpnormmap.lib
    gNormalMapAtomicPipelines[0] = RpNormMapGetAtomicPipeline(rpNORMMAPATOMICSTATICPIPELINE);
    gNormalMapAtomicPipelines[1] = RpNormMapGetAtomicPipeline(rpNORMMAPATOMICSKINNEDPIPELINE);
    dbglog("normalmap: pipelines %p %p", gNormalMapAtomicPipelines[0], gNormalMapAtomicPipelines[1]);
    if(!gNormalMapAtomicPipelines[0] && !gNormalMapAtomicPipelines[1])
        dbglog("normalmap: WARNING attach succeeded but no atomic pipelines were created");

    // Install the three hooks exactly once, after the pipelines exist.
    // 0x5DA610 goes through a trampoline so the original body (and its
    // mid-body grass patches) still runs; 0x5D7F40 is chained onto whatever
    // buildingPipe.cpp installed earlier.
    normalmap_installCustomPipeHook();
    normalmap_installCBPipelineChain();
    normalmap_installCCPCPipelineChain();
    dbglog("normalmap: hooks installed");

    normalmapInitialized = true;
    dbglog("normalmap: initialization complete");
}

void normalmap_init()
{
    // Runs from DllMain (InjectDelayedPatches). Install the 0x53D903
    // interception here; the plugin attach itself happens when the game calls
    // that site during CGame init, BEFORE assets load (AN6 #2).
    if(s_attachHookInstalled)
        return;
    s_attachHookInstalled = true;

    if(*(BYTE *)0x53D903 != 0xE8)
    {
        dbglog("normalmap: 0x53D903 is not an E8 call (byte %02X) - attach interception NOT installed",
               *(BYTE *)0x53D903);
        return;
    }
    // Chain: main.cpp intercepts the same call site later (myPluginAttach).
    InterceptCall(&s_prevPipelinePluginAttach, normalmap_pluginAttachHook, 0x53D903);
    dbglog("normalmap: 0x53D903 attach interception installed (prev=%p)", (void *)s_prevPipelinePluginAttach);
}

void normalmap_shutdown()
{
    if(!normalmapInitialized)
        return;

    DestroyLight();
    normalmapInitialized = false;
}
