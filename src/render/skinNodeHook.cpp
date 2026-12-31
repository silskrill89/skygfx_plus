#include "skygfx.h"
#include "skinNodeHook.h"

#include <stddef.h>
#include <string.h>

// ===========================================================================
// Exe evidence (GTA SA v1.0 US gta_sa.exe, image base 0x400000; all
// addresses are virtual).
//
// The D3D9 skin node definition:
//   0x8DED08  RxNodeDefinition nodeD3D9SkinAtomicAllInOne.csl
//             +0x00 name               = "nodeD3D9SkinAtomicAllInOne.csl"
//             +0x04 nodeBody           = 0x7C7B90
//             +0x10 pipelineNodeInit   = 0x7CB240
//
//   0x7CB240  pipeline node init (arg = RxPipelineNode *self):
//             eax = [self+0x14]              ; self->privateData
//             [eax+0x00] = 0x756DF0          ; unconditional
//             [eax+0x04] = 0x757400          ; unconditional
//             if([0xC978E4] != 0)            ; vertex-shader path
//                 [eax+0x14] = 0x761030     ; <-- the slot this hook owns
//             else every slot from +0x08 on is set to NULL
//
//   0x7C8568  the call site, inside the skin node's per-material loop:
//             push edx / push eax / push edi / push ebp
//             call dword ptr [ecx+0xc]       ; ecx = privateData+8
//             => four dword arguments, __cdecl (0x761030 ends in a bare
//                `ret`, the caller does the `add esp`).
//
//   0x761030  the mesh-render callback itself:
//             esi = arg2  ([esp+0xc] right after `push esi`)
//             edi = arg1  ([esp+0xc] right after `push edi`)
//             [esi+8]     -> material; [material+0] = RwTexture* handed to
//                            RwD3D9SetTexture(texture, 0)   (0x76105B-65)
//             [esi+0x10]  = IDirect3DVertexShader9*  (0x7610EA-108)
//             [esi+0x14..0x20] = baseIndex/numVertices/startIndex/
//                            numPrimitives for DrawIndexedPrimitive
//             [edi+8]     = index buffer (gates the indexed draw)
//             [edi+0xc]   = primitive type
//             => arg1 = RxD3D9ResEntryHeader*, arg2 = RxD3D9InstanceData*
//                (the RW 3.6 layout matches the SDK headers we compile
//                against; the two offsetof asserts below pin that).
// ===========================================================================

// --- verified addresses / offsets (see evidence above) ---
static const uintptr_t SkinNode_NodeDefAddr    = 0x8DED08;
static const char     *SkinNode_NodeDefName    = "nodeD3D9SkinAtomicAllInOne.csl";
static const uintptr_t SkinNode_NodeInitAddr   = 0x7CB240;
static const uintptr_t SkinNode_MeshRenderAddr = 0x761030;
static const uintptr_t SkinNode_PdBeginAddr    = 0x756DF0;
static const uintptr_t SkinNode_PdLightingAddr = 0x757400;
static const uint32_t  SkinNode_PdMeshRenderOff = 0x14;

// The exe reads privateData and the material at exactly these offsets.
static_assert(offsetof(RxPipelineNode, privateData) == 0x14,
              "RxPipelineNode::privateData must be +0x14 (exe 0x7CB246)");
static_assert(offsetof(RxD3D9InstanceData, material) == 0x08,
              "RxD3D9InstanceData::material must be +0x08 (exe 0x76105B)");

// The ABI at 0x7C8568: four dword arguments, __cdecl. The shipped callback
// only reads the first two; the wrapper forwards all four unchanged.
typedef RwBool (__cdecl *SkinMeshRenderFn)(RxD3D9ResEntryHeader *resEntryHeader,
                                           RxD3D9InstanceData *instanceData,
                                           void *arg3,
                                           void *arg4);

static SkinMeshRenderFn SkinNode_PrevMeshRender = NULL;
static void *SkinNode_HookedPrivateData = NULL;
static bool  SkinNode_Installed = false;
static bool  SkinNode_GaveUp = false;

// ---------------------------------------------------------------------------
// SEH-guarded memory access: every pointer read out of the exe is verified
// before use, and a stale pipeline (device reset) must degrade to "not
// installed", never to a crash.
// ---------------------------------------------------------------------------
static bool SkinNode_SafeReadPtr(void *base, uint32_t offset, void **out)
{
    bool ok = false;
    *out = NULL;
    __try {
        *out = *(void**)((uint8*)base + offset);
        ok = true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        *out = NULL;
        ok = false;
    }
    return ok;
}

static bool SkinNode_SafeWritePtr(void *base, uint32_t offset, void *value)
{
    bool ok = false;
    __try {
        *(void**)((uint8*)base + offset) = value;
        ok = true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    return ok;
}

// The node definition is identified by its name string and by the pipeline
// node init entry point, both read from the exe's static data.
static bool SkinNode_NodeDefVerified(RxNodeDefinition **outDef)
{
    bool ok = false;
    *outDef = NULL;
    __try {
        RxNodeDefinition *def = (RxNodeDefinition*)SkinNode_NodeDefAddr;
        const char *name = def->name;
        if(name && strcmp(name, SkinNode_NodeDefName) == 0 &&
           (uintptr_t)def->nodeMethods.pipelineNodeInit == SkinNode_NodeInitAddr){
            *outDef = def;
            ok = true;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        *outDef = NULL;
        ok = false;
    }
    return ok;
}

// ---------------------------------------------------------------------------
// Texture resolution
// ---------------------------------------------------------------------------

// RwRaster -> IDirect3DTexture9: the D3D9 raster extension stores the
// texture at a runtime offset (global 0xB4E9E0). The pointer is validated
// before the cast, same rule as chars.cpp / vehiclePipe.cpp. Both exe-owned
// reads sit under SEH: a stale raster must degrade to NULL, never fault.
static IDirect3DTexture9 *SkinNode_RasterToD3DTex(RwRaster *ras)
{
    if(!ras)
        return NULL;
    IDirect3DTexture9 *cand = NULL;
    __try {
        DWORD extOff = *(DWORD*)0xB4E9E0;
        if(extOff != 0 && extOff < 0x100000)
            cand = *(IDirect3DTexture9**)((uint8*)ras + extOff);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        cand = NULL;
    }
    if(!cand || (uintptr_t)cand < 0x10000u || ((uintptr_t)cand & 3u))
        return NULL;
    return cand;
}

struct SkinBind {
    RpMaterial        *material;   // instance material (arg2+0x08)
    RwTexture         *texture;    // material->texture
    RwRaster          *raster;     // texture->raster
    IDirect3DTexture9 *d3dTex;     // raster's D3D9 texture
};

// Resolve the material being drawn from the instance data handed to the
// callback. Returns true only when the whole chain ends in a sampleable D3D9
// texture; every field is still filled for the receipt.
static bool SkinNode_ResolveBind(RxD3D9InstanceData *inst, SkinBind *out)
{
    bool ok = false;
    out->material = NULL;
    out->texture = NULL;
    out->raster = NULL;
    out->d3dTex = NULL;
    if(!inst)
        return false;
    __try {
        RpMaterial *mat = inst->material;
        if(mat){
            out->material = mat;
            RwTexture *tex = mat->texture;
            if(tex){
                out->texture = tex;
                RwRaster *ras = tex->raster;
                if(ras){
                    out->raster = ras;
                    IDirect3DTexture9 *d3d = SkinNode_RasterToD3DTex(ras);
                    if(d3d){
                        out->d3dTex = d3d;
                        ok = true;
                    }
                }
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        out->material = NULL;
        out->texture = NULL;
        out->raster = NULL;
        out->d3dTex = NULL;
        ok = false;
    }
    return ok;
}

// ---------------------------------------------------------------------------
// Stage-0 repair, run before the original per-material bind.
//
// Target is the material texture when it resolves to a D3D9 texture,
// otherwise the sampleable white fallback, otherwise an explicit unbind.
// Both layers are checked: the RW cache through RwRenderStateGet, the device
// through IDirect3DDevice9::GetTexture. On a disagreement the cache is
// parked and re-set (a cache only transitions on a value change) and the
// device is pinned raw - the device is the authority on what is bound.
// ---------------------------------------------------------------------------
static void SkinNode_RepairStage0Impl(RxD3D9InstanceData *inst)
{
    IDirect3DDevice9 *dev = d3d9device;
    if(!dev)
        return;

    SkinBind bind;
    const bool matOk = SkinNode_ResolveBind(inst, &bind);

    // gpWhiteTexture->raster is game-owned: read it through SafeReadPtr so a
    // stale/cleared global yields NULL instead of faulting.
    RwRaster *whiteRas = NULL;
    if(gpWhiteTexture){
        void *whiteRasRaw = NULL;
        if(SkinNode_SafeReadPtr(gpWhiteTexture, (uint32_t)offsetof(RwTexture, raster),
                                &whiteRasRaw))
            whiteRas = (RwRaster*)whiteRasRaw;
    }
    IDirect3DTexture9 *whiteTex = SkinNode_RasterToD3DTex(whiteRas);

    RwRaster *wantRas = NULL;
    IDirect3DTexture9 *wantTex = NULL;
    if(matOk){
        wantRas = bind.raster;
        wantTex = bind.d3dTex;
    }else if(whiteTex){
        wantRas = whiteRas;
        wantTex = whiteTex;
    }

    // RW cache layer (stage-0 texture raster).
    void *cacheRaw = NULL;
    RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &cacheRaw);
    RwRaster *cacheRas = (RwRaster*)cacheRaw;
    if(cacheRas == (RwRaster*)0xFFFFFFFF)
        cacheRas = NULL;	// failed Get sentinel

    // Device layer.
    IDirect3DBaseTexture9 *devTex = NULL;
    if(FAILED(dev->GetTexture(0, &devTex)))
        devTex = NULL;

    if(cacheRas == wantRas && devTex == (IDirect3DBaseTexture9*)wantTex){
        if(devTex)
            devTex->Release();
        return;
    }

    if(dbglog_throttle("skinmat")){
        dbglog("[SkinMat] mat=%p tex=%p ras=%p dev=%p d3d=%p -> cache=%p ras=%p d3d=%p",
               (void*)bind.material, (void*)bind.texture, (void*)bind.raster,
               (void*)devTex, (void*)bind.d3dTex,
               (void*)cacheRas, (void*)wantRas, (void*)wantTex);
    }

    // L1 park -> target through the RW cache; L3 raw device pin. An explicit
    // unbind (target NULL) parks NULL: never park a raster that resolved to
    // no D3D texture.
    RwRaster *park = (wantRas == whiteRas || wantRas == NULL) ? NULL : whiteRas;
    pipeRwParkSet(rwRENDERSTATETEXTURERASTER, (RwUInt32)park, (RwUInt32)wantRas);
    dev->SetTexture(0, wantTex);	// NULL is a deliberate unbind

    if(devTex)
        devTex->Release();
}

// SEH fence: repair is fail-open. A fault inside the repair must not skip the
// original mesh-render callback (the draw would be lost or the game would
// crash); it degrades to "original callback runs".
static void SkinNode_RepairStage0(RxD3D9InstanceData *inst)
{
    __try {
        SkinNode_RepairStage0Impl(inst);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        if(dbglog_first("skin_node_repair_fault"))
            dbglog("[SkinHook] stage-0 repair fault inst=%p absorbed; original callback runs",
                   (void*)inst);
    }
}

// ---------------------------------------------------------------------------
// Chained mesh-render callback: same ABI as 0x761030, our repair first, the
// original after it.
// ---------------------------------------------------------------------------
static RwBool __cdecl SkinNode_MeshRenderWrapper(RxD3D9ResEntryHeader *resEntryHeader,
                                                 RxD3D9InstanceData *instanceData,
                                                 void *arg3,
                                                 void *arg4)
{
    SkinNode_RepairStage0(instanceData);
    if(SkinNode_PrevMeshRender)
        return SkinNode_PrevMeshRender(resEntryHeader, instanceData, arg3, arg4);
    return TRUE;
}

// ---------------------------------------------------------------------------
// Install
// ---------------------------------------------------------------------------
bool SkinNode_InstallHook(void)
{
    if(SkinNode_GaveUp)
        return false;

    // Re-verify the latch: a pipeline re-init (device reset) can put the
    // original callback back into the slot. The cached pd must first be
    // proven to still be the LIVE skinPipe node's privateData: after a
    // pipeline rebuild/reset it dangles, and reading/writing through it
    // would touch freed memory. A stale pd degrades to a fresh lookup.
    if(SkinNode_Installed && SkinNode_HookedPrivateData){
        void *cachedPd = SkinNode_HookedPrivateData;
        void *livePd = NULL;
        RxPipeline *livePipe = skinPipe;
        if(livePipe){
            RxPipelineNode *liveNode =
                RxPipelineFindNodeByName(livePipe, SkinNode_NodeDefName, NULL, NULL);
            if(liveNode)
                SkinNode_SafeReadPtr(liveNode,
                                     (uint32_t)offsetof(RxPipelineNode, privateData),
                                     &livePd);
        }
        if(livePd != cachedPd){
            if(dbglog_first("skin_node_stale"))
                dbglog("[SkinHook] stale privateData pd=%p live=%p pipe=%p -> re-acquiring",
                       cachedPd, livePd, (void*)livePipe);
            SkinNode_Installed = false;
            SkinNode_HookedPrivateData = NULL;
        }else{
            void *slot = NULL;
            if(SkinNode_SafeReadPtr(cachedPd, SkinNode_PdMeshRenderOff, &slot)){
                if(slot == (void*)&SkinNode_MeshRenderWrapper)
                    return true;
                if(slot == (void*)SkinNode_PrevMeshRender){
                    if(SkinNode_SafeWritePtr(cachedPd, SkinNode_PdMeshRenderOff,
                                             (void*)&SkinNode_MeshRenderWrapper)){
                        dbglog("[SkinNode] re-installed after pipeline re-init pd=%p", cachedPd);
                        return true;
                    }
                }
            }
            SkinNode_Installed = false;
            SkinNode_HookedPrivateData = NULL;
        }
    }

    RxPipeline *pipe = skinPipe;
    if(!pipe)
        return false;	// pipeline not created yet - retry later

    RxNodeDefinition *def = NULL;
    if(!SkinNode_NodeDefVerified(&def)){
        dbglog_err("[SkinNode] node definition verification failed at %p", (void*)SkinNode_NodeDefAddr);
        SkinNode_GaveUp = true;
        return false;
    }

    RxPipelineNode *node = RxPipelineFindNodeByName(pipe, def->name, NULL, NULL);
    if(!node)
        return false;	// node not in the pipeline yet - retry later

    void *pd = NULL;
    if(!SkinNode_SafeReadPtr(node, (uint32_t)offsetof(RxPipelineNode, privateData), &pd) || !pd)
        return false;	// pipelineNodeInit has not run yet - retry later

    void *cbBegin = NULL, *cbLighting = NULL, *slot = NULL;
    SkinNode_SafeReadPtr(pd, 0x00, &cbBegin);
    SkinNode_SafeReadPtr(pd, 0x04, &cbLighting);
    SkinNode_SafeReadPtr(pd, SkinNode_PdMeshRenderOff, &slot);

    if(slot == (void*)&SkinNode_MeshRenderWrapper){
        SkinNode_HookedPrivateData = pd;
        SkinNode_Installed = true;
        return true;
    }

    if(slot == NULL){
        // Either the node init has not run yet or the game took the
        // non-vertex-shader path (which NULLs the slot). Retry quietly.
        if(dbglog_first("skin_node_notready"))
            dbglog("[SkinNode] mesh-render slot is NULL (pd=%p cb0=%p cb1=%p) - retrying",
                   pd, cbBegin, cbLighting);
        return false;
    }

    if(cbBegin != (void*)SkinNode_PdBeginAddr ||
       cbLighting != (void*)SkinNode_PdLightingAddr ||
       slot != (void*)SkinNode_MeshRenderAddr){
        dbglog_err("[SkinNode] private data verification failed pd=%p cb0=%p cb1=%p mesh=%p (expected %p/%p/%p)",
                   pd, cbBegin, cbLighting, slot,
                   (void*)SkinNode_PdBeginAddr, (void*)SkinNode_PdLightingAddr,
                   (void*)SkinNode_MeshRenderAddr);
        SkinNode_GaveUp = true;
        return false;
    }

    SkinNode_PrevMeshRender = (SkinMeshRenderFn)slot;
    if(!SkinNode_SafeWritePtr(pd, SkinNode_PdMeshRenderOff, (void*)&SkinNode_MeshRenderWrapper)){
        dbglog_err("[SkinNode] write failed pd=%p", pd);
        SkinNode_GaveUp = true;
        return false;
    }

    SkinNode_HookedPrivateData = pd;
    SkinNode_Installed = true;
    dbglog("[SkinNode] hooked mesh-render pd=%p %p -> %p (node=%p pipe=%p)",
           pd, slot, (void*)&SkinNode_MeshRenderWrapper, (void*)node, (void*)pipe);
    return true;
}
