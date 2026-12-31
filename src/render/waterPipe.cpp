// waterPipe.cpp - water pipe core (split: see water_shared.h role map).
#include "water_shared.h"


// ============================================================
// Water Pipe - Xbox/IV/V water styles (shading-only waves)
// VS: Water_VS.hlsl  (shared by all styles)
// PS: Water_Parallax.hlsl — four style entry points, one CSO each:
//     main_xbox -> Water_Parallax.cso (Xbox/PS2-style core, default)
//     main_iv   -> Water_IV.cso       (GTA IV look)
//     main_v    -> Water_V.cso        (GTA V / RAGE look)
//     main_gta5 -> Water_GTA5.cso      (dedicated RAGE port of the GTA V water
//                                      shader sources)
// INI waterStyle selects the shader entry + constant preset (NOT a separate
// draw path); INI waterQuality 0-3 gates cost inside every style (0 = one
// normal layer + timecyc colour + vertex-alpha only, 1 = + dual normals +
// depth ramp, 2 = + refraction/depth copy + foam + shore blend, 3 = + sun
// pierce + fine layer x3.7 + wide shore sampling). The scene/depth copies
// only run at tier >= 2; tiers 0/1 fall back to hardware SRCALPHA blending
// against the framebuffer (live translucency, zero texture cost).
//
// REWRITE core (kept): the water plane geometry is NEVER displaced — wave
// motion lives entirely in shading (scrolling mip-mapped detail normals).
// Colour, alpha and reflection tint come from SA's timecycle (CTimeCycle
// m_CurrentColours) with the INI waterDeep*/waterShallow* keys as optional
// overrides (waterUseTimecycle=0). Scene depth (INTZ copy) drives
// shallow->deep colour, translucency and soft shore/water blending.
// ============================================================

bool g_waterParallaxActive = false;
float g_waterTime = 0.0f;

// Depth source for water s2 sampling. Normally g_depthTexture (full-res INTZ
// copy). Falls back to g_ssaoDepthTex (depth-prepass R32F alias, may be
// quarter-res) when INTZ copy is unavailable but prepass depth exists.
extern IDirect3DTexture9 *g_ssaoDepthTex;
IDirect3DTexture9 *g_waterDepthSampleTex = NULL;

// Depth-source SEMANTICS for the s2 sample (Water_Parallax c8.z):
//   0 = none    — no depth; the shader uses its distance-graded fallback column
//   1 = intz    — full-res INTZ window-z, FULL scene coverage (terrain, sky
//                 far-clear = genuinely open/deep water)
//   2 = prepass — quarter-res depth-prepass alias or a PostFX copy sourced
//                 from it: PBR building/vehicle meshes ONLY, clear = 1.0 =
//                 far. PARTIAL coverage: the shader clamps it per-pixel
//                 (WaterColumnSetup trust ramp) or uncovered far-clear pixels
//                 would read as a kilometres-deep ocean (flat navy wedge) and
//                 coverage edges as quarter-res speckle / crisp polygon
//                 patches. postfx_depth.cpp's copy helper silently sources
//                 the prepass when INTZ is gone, so a "successful" copy is
//                 NOT proof of full coverage — classify the actual source.
int g_waterDepthSrc = 0;

// Classify the depth source behind this frame's g_depthTexture content with
// the exact rule PostFX_CopyDepthToTexture picks its source by: full INTZ
// only when INTZ exists AND is the live depth-stencil; anything else is the
// partial prepass (or unverifiable -> conservative partial). Cheap pointer
// compares + one Get/Release; runs only when a depth source is assigned.
static int WaterClassifyDepthSrc(void)
{
    if(!g_intzTex || !g_intzSurf) return 2;
    if(!g_d3dDevice) return 2;
    IDirect3DSurface9 *ds = NULL;
    if(FAILED(g_d3dDevice->GetDepthStencilSurface(&ds)) || !ds) return 2;
    int src = (ds == g_intzSurf) ? 1 : 2;
    ds->Release();
    return src;
}

// legacyFaithful master switch (docs/reports/legacy-faithful-plan.md §2.2,
// F20-F25): true => the whole custom water pipeline is skipped and vanilla
// CWaterLevel::RenderWater (0x6EF650) draws the water with its own waves,
// colour/alpha and rasters. Reads the effective config only; legacyFaithful=0
// makes every gate in the water TU a no-op (bit-identical default behaviour).
static inline bool waterLegacyFaithful(void)
{
	return config && config->legacyFaithful != 0;
}

// INI `SkyGfx/waterFresnelSplit` (read in main.cpp next to the other water
// keys, default 1): 1 = fresnel-split composite (reflection + refraction both
// live every view direction), 0 = the legacy lerp(scene, surf, opacity)
// composite as a per-user rollback. Kept OUT of the config struct on purpose —
// it is a water-pipe-local switch, not a shared setting.
int g_waterFresnelSplit = 1;

// ---- GTA5 style CSO bind ----
// main_gta5 compiles to Water_GTA5.cso (fast_build.py multi_entry) and is
// embedded as IDR_WATER_GTA5 by the resource lane. The guarded define keeps
// this TU correct the moment resources/resource.h gains the ID (skygfx.h
// includes it); while the .rc row is absent FindResource fails once, the
// handle stays NULL and waterPipe_pixelShader falls back to the V entry.
#ifndef IDR_WATER_GTA5
#define IDR_WATER_GTA5 247
#endif
extern void makePS(int res, void **sh);   // pipelinecommon.cpp
static void *s_waterGTA5 = nullptr;
static bool s_waterGTA5Tried = false;

// Style-selecting pixel shader lookup. Missing entries fall back to the
// Xbox core so the draw never binds a stale shader; the hook gate calls this
// too so a style whose CSO failed to load degrades instead of garbage-draws.
void *waterPipe_pixelShader(void)
{
	// F24 (legacyFaithful): no style selection and no lazy style CSO load.
	// Returning NULL makes main_scene's hook gate treat the water pipe as
	// unavailable (vanilla draw), same as a missing style shader.
	if(waterLegacyFaithful()) return nullptr;
	switch(config ? config->waterStyle : WATER_STYLE_XBOX){
	case WATER_STYLE_IV:  if(Water_IV) return Water_IV; break;
	case WATER_STYLE_V:   if(Water_V)  return Water_V;  break;
	case WATER_STYLE_GTA5:
		// Lazy one-shot load of the dedicated RAGE entry (makePS caches in the
		// handle). Until the CSO is embedded the V entry is the closest look.
		if(!s_waterGTA5 && !s_waterGTA5Tried){
			s_waterGTA5Tried = true;
			makePS(IDR_WATER_GTA5, &s_waterGTA5);
		}
		if(s_waterGTA5) return s_waterGTA5;
		if(Water_V) return Water_V;
		break;
	default: if(Water_Parallax) return Water_Parallax; break;
	}
	if(Water_Parallax) return Water_Parallax;
	if(Water_IV) return Water_IV;
	return Water_V;
}

// Style of the shader entry that will ACTUALLY run this draw. waterStyle
// selects the entry, but waterPipe_pixelShader() falls back to any available
// CSO when the selected one failed to load; the constant preset and the
// c19-c22 profile must follow the ENTRY, not the INI, or a fallback draw
// mixes one style's body with another style's constants (e.g. IV's 0.0512/
// 0.256 normal amplitudes in the Xbox normal sum, or Xbox's 1.0 layer scale
// in the IV world-space UV mapping). Pointer identity is exact: each style
// owns its own embedded CSO.
int WaterShaderStyle(const void *ps)
{
	if(ps == Water_IV) return WATER_STYLE_IV;
	if(ps == Water_V)  return WATER_STYLE_V;
	if(s_waterGTA5 && ps == s_waterGTA5) return WATER_STYLE_GTA5;
	return WATER_STYLE_XBOX;
}

RwCamera *&ccamera = *(RwCamera**)0xC170C4;
IDirect3DDevice9 *g_d3dDevice = nullptr;

// Frame state in effect before the water draw. The water plane renders
// double-sided (single unified pass, no front/backface split) and re-authors
// the alpha/blend/fog/depth block, so every value it touches is snapshotted
// into this POD and put back by RestoreWaterDrawState.
//
// One struct, not loose statics: waterPipe_setRenderState captures it on the
// STACK and fences the whole state-owning section with __try/__finally, so a
// fault mid-setup restores from the stack copy immediately instead of leaking.
// Only a fully configured draw publishes it to s_pendingWater for the
// post-draw waterPipe_restoreRenderState. s_pendingWaterValid is the pairing
// token: restore runs exactly when a snapshot was published -- never gated on
// g_waterParallaxActive, which a config/debug-menu change mid-draw can flip.
//
// THREE LAYERS (same doctrine as pipeDeviceStateSet, pipelinecommon.cpp):
// the rw fields below are L1; drv/dev carry L2 (RW D3D9 driver cache) and L3
// (raw device) for the alpha/blend/depth block the draw forces. An
// L1-only restore cannot repair a device that drifted behind the cache:
// RwRenderStateSet no-ops when L1 already holds the value, and the pre-draw
// flush is applied[]-gated, so the forced values survived a faulted or
// interleaved draw. RestoreWaterDrawState replays the block through
// pipeDeviceStateSet, which writes all three layers.
struct WaterStateLeg {
    DWORD alphaBlend;   // D3DRS_ALPHABLENDENABLE
    DWORD srcBlend;     // D3DRS_SRCBLEND
    DWORD destBlend;    // D3DRS_DESTBLEND
    DWORD zWrite;       // D3DRS_ZWRITEENABLE
    DWORD alphaTest;    // D3DRS_ALPHATESTENABLE
    DWORD alphaFunc;    // D3DRS_ALPHAFUNC
    DWORD alphaRef;     // D3DRS_ALPHAREF
    DWORD zEnable;      // D3DRS_ZENABLE (rwRENDERSTATEZTESTENABLE)
    DWORD fogEnable;    // D3DRS_FOGENABLE — the draw forces it off through
                        // all three layers (water_upload.cpp); an L1-only
                        // restore would leave the device fogged while the
                        // rw cache claims fog-off (the [WaterDraw] fog=
                        // receipt exposed exactly that drift).
};

struct WaterDrawState {
    RwUInt32 cull;
    int srcBlend;
    int destBlend;
    int vtxAlpha;
    int fog;
    int zTest;
    int zWrite;
    WaterStateLeg drv;   // L2: RW driver cache before the draw
    WaterStateLeg dev;   // L3: raw device before the draw
    // Sampler stages this draw actually binds (bit n = stage n; stage 3 is
    // another lane's and never set). RestoreWaterDrawState unbinds/resets
    // exactly these -- a tier 0/1 or depth-less draw must not pay the raw
    // SetTexture + 5 sampler calls for stages it never touched.
    unsigned char stages;
    // Vertex format in effect before the draw. WaterSetDrawState now binds
    // the water FVF (XYZ|NORMAL|DIFFUSE|TEX1 = the 36-byte RwIm3DVertex
    // layout Water_VS expects) because the direct DrawIndexedPrimitiveUP no
    // longer goes through RwIm3DTransform; the incoming FVF (or vertex
    // declaration, FVF==0 case) is captured here and replayed by
    // RestoreWaterDrawState. vdecl holds one AddRef'd reference released by
    // the restore (never by shutdown -- the device may already be gone).
    DWORD fvf;
    IDirect3DVertexDeclaration9 *vdecl;
};

// Pre-seeded with the game's SA/re3 defaults so a failed Get can never leave
// one as garbage (grassRenderCallback gotcha); each Get is also preceded by
// its default in CaptureWaterDrawState.
static WaterDrawState s_pendingWater = {
    rwCULLMODECULLBACK, rwBLENDSRCALPHA, rwBLENDINVSRCALPHA, 0, 1, 1, 1,
    { TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, TRUE, TRUE, D3DCMP_GREATEREQUAL, 1, TRUE, TRUE },
    { TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, TRUE, TRUE, D3DCMP_GREATEREQUAL, 1, TRUE, TRUE },
    (unsigned char)((1u<<0)|(1u<<1)|(1u<<2)|(1u<<4)),
    0, NULL
};
bool s_pendingWaterValid = false;

// The nine states of the alpha/blend/depth/fog block, in WaterStateLeg field
// order.
static const D3DRENDERSTATETYPE s_waterAlphaStates[9] = {
    D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND,
    D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC,
    D3DRS_ALPHAREF, D3DRS_ZENABLE, D3DRS_FOGENABLE
};

// Snapshot ONE layer of the alpha block. Pre-seeded with the game's SA/re3
// defaults so a failed Get can never hand garbage to the restore (same
// grassRenderCallback gotcha as the rw capture below). layer3 reads the raw
// device (IDirect3DDevice9); otherwise the RW D3D9 driver cache is read.
static void CaptureWaterStateLeg(WaterStateLeg *leg, bool layer3)
{
    leg->alphaBlend = TRUE;
    leg->srcBlend   = D3DBLEND_SRCALPHA;
    leg->destBlend  = D3DBLEND_INVSRCALPHA;
    leg->zWrite     = TRUE;
    leg->alphaTest  = TRUE;
    leg->alphaFunc  = D3DCMP_GREATEREQUAL;
    leg->alphaRef   = 1;
    leg->zEnable    = TRUE;
    leg->fogEnable  = TRUE;
    DWORD *out[9] = {
        &leg->alphaBlend, &leg->srcBlend, &leg->destBlend, &leg->zWrite,
        &leg->alphaTest, &leg->alphaFunc, &leg->alphaRef, &leg->zEnable,
        &leg->fogEnable
    };
    if(layer3){
        if(!g_d3dDevice) return;
        for(int i = 0; i < 9; i++){
            DWORD v = *out[i];
            if(FAILED(g_d3dDevice->GetRenderState(s_waterAlphaStates[i], &v)))
                v = *out[i];   // failed Get: keep the pre-seeded default
            *out[i] = v;
        }
    }else{
        for(int i = 0; i < 9; i++){
            RwUInt32 v = *out[i];
            RwD3D9GetRenderState((RwUInt32)s_waterAlphaStates[i], &v);
            *out[i] = (DWORD)v;
        }
    }
}

// Pick the value the restore replays for one state. L2 (RW driver cache) is
// what the pre-draw flush pushes to the device, so it wins when it holds a
// real value for the state. The raw L3 leg covers a driver slot still holding
// the 0xFFFFFFFF "never applied" sentinel (or an out-of-domain value), and the
// L1-derived fallback is last. pipeDeviceStateSet then writes ALL THREE layers
// to this value, so a drifted device cannot survive the restore.
static DWORD ResolveWaterRestore(DWORD l2, DWORD l3, DWORD l1, DWORD lo, DWORD hi)
{
    if(l2 >= lo && l2 <= hi) return l2;
    if(l3 >= lo && l3 <= hi) return l3;
    if(l1 >= lo && l1 <= hi) return l1;
    return lo;
}

// Snapshot the frame's state before the water draw mutates any of it.
static void CaptureWaterDrawState(WaterDrawState *s)
{
    s->srcBlend = rwBLENDSRCALPHA;
    s->destBlend = rwBLENDINVSRCALPHA;
    s->vtxAlpha = 0;
    s->fog = 1;
    s->cull = rwCULLMODECULLBACK;
    s->zTest = 1;
    s->zWrite = 1;
    s->stages = 0;   // filled by the caller once it knows what the draw binds
    // Vertex format before the draw (WaterSetDrawState binds the water FVF so
    // the direct DrawIndexedPrimitiveUP reads the 36-byte RwIm3DVertex layout
    // the VS expects). Pre-seed, then read the raw device: GetVertexDeclaration
    // AddRefs (released by the restore); a failed Get leaves the pair empty.
    s->fvf = 0;
    s->vdecl = nullptr;
    if(g_d3dDevice){
        DWORD fvf = 0;
        if(SUCCEEDED(g_d3dDevice->GetFVF(&fvf))) s->fvf = fvf;
        IDirect3DVertexDeclaration9 *vd = nullptr;
        if(SUCCEEDED(g_d3dDevice->GetVertexDeclaration(&vd)) && vd) s->vdecl = vd;
    }
    RwRenderStateGet(rwRENDERSTATESRCBLEND, (void*)&s->srcBlend);
    RwRenderStateGet(rwRENDERSTATEDESTBLEND, (void*)&s->destBlend);
    RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)&s->vtxAlpha);
    RwRenderStateGet(rwRENDERSTATEFOGENABLE, (void*)&s->fog);
    RwRenderStateGet(rwRENDERSTATECULLMODE, (void*)&s->cull);
    RwRenderStateGet(rwRENDERSTATEZTESTENABLE, (void*)&s->zTest);
    RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, (void*)&s->zWrite);
    s->vtxAlpha = s->vtxAlpha ? 1 : 0;
    s->fog = s->fog ? 1 : 0;
    s->zTest = s->zTest ? 1 : 0;
    s->zWrite = s->zWrite ? 1 : 0;
    // cull keeps the RAW enum the frame had (CULLNONE / CULLBACK / CULLFRONT
    // / ...): RestoreWaterDrawState puts back exactly what was read instead
    // of a normalised BACK/NONE guess.
    // L2 + L3 legs of the alpha/blend/depth block (see WaterStateLeg): captured after the
    // rw reads, still before the draw mutates anything.
    CaptureWaterStateLeg(&s->drv, false);
    CaptureWaterStateLeg(&s->dev, true);
}

// Put a snapshot back. Shared by the __finally fence in
// waterPipe_setRenderState (fault path, stack copy) and
// waterPipe_restoreRenderState (normal path, published copy) so both exits are
// identical. Textures are unbound through the same raw-device API the bind
// used (SetTexture), and every sampler stage the draw touched is reset.
static void RestoreWaterDrawState(const WaterDrawState *s)
{
    RwD3D9SetPixelShader(nullptr);
    RwD3D9SetVertexShader(nullptr);
    // Vertex format back to what the frame had before the draw. WaterSetDrawState
    // bound the water FVF (0x152); replay the captured vertex declaration when
    // one was live (FVF==0 case) or the captured FVF otherwise, through both
    // RW's API (updates its FVF/declaration shadow used by the pre-draw flush)
    // and the raw device. The captured declaration reference is released here
    // exactly once (the snapshot is restored once per draw: fault path OR the
    // post-draw path, never both).
    if(s->vdecl){
        RwD3D9SetVertexDeclaration(s->vdecl);
        if(g_d3dDevice) g_d3dDevice->SetVertexDeclaration(s->vdecl);
        s->vdecl->Release();
    }else if(s->fvf){
        RwD3D9SetFVF(s->fvf);
        if(g_d3dDevice) g_d3dDevice->SetFVF(s->fvf);
    }
    // Unbind and reset ONLY the sampler stages this draw bound (s->stages,
    // bit n = stage n). Stage 1 (detail normals) is always bound; stages 0/2/4
    // only when the draw actually used them, so a tier 0/1 or depth-less draw
    // skips the raw calls it never made.
    if(g_d3dDevice){
        for(int stage = 0; stage <= 4; stage++){
            if(stage == 3) continue;   // s3 belongs to another lane's bind
            if(!(s->stages & (1u << stage))) continue;
            g_d3dDevice->SetTexture(stage, nullptr);
            g_d3dDevice->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
            g_d3dDevice->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
            g_d3dDevice->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
            g_d3dDevice->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
            g_d3dDevice->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
        }
    }
    // Only a raw stage-0 bind desyncs RW's raster cache.
    if(s->stages & (1u << 0))
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
    // Stage 0 was set to CLAMP + MIPFILTER NONE for the scene copy; leaving
    // that leaked into the next stage-0 consumer bound through the RW cache
    // (tiling building/floor textures then edge-smear instead of wrapping -- a
    // three-layer doctrine violation: restore every state you modify). RW
    // re-applies a texture's own filter/addressing bits on the next bind, so
    // the linear/wrap default above is safe for every consumer.
    // Blend/alpha/fog/cull/depth back to the frame's own values.
    // The alpha/blend/depth block replays through pipeDeviceStateSet so L1 (rw cache),
    // L2 (RW driver cache) and L3 (raw device) move together: the old
    // L1-only RwRenderStateSet no-ops when the cache already holds the value
    // -- exactly what the draw (or a foreign raw writer in between) leaves
    // behind -- and the applied[]-gated flush then skips the device write, so
    // the forced values survived. Values resolve L2 -> L3 -> L1 (see
    // ResolveWaterRestore), so a sentinel or out-of-domain capture can never
    // reach the device.
    pipeDeviceStateSet(D3DRS_SRCBLEND,
        ResolveWaterRestore(s->drv.srcBlend, s->dev.srcBlend,
                            (DWORD)s->srcBlend, 1, 15));
    pipeDeviceStateSet(D3DRS_DESTBLEND,
        ResolveWaterRestore(s->drv.destBlend, s->dev.destBlend,
                            (DWORD)s->destBlend, 1, 15));
    pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE,
        ResolveWaterRestore(s->drv.alphaBlend, s->dev.alphaBlend,
                            s->vtxAlpha ? TRUE : FALSE, 0, 1));
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)s->cull);
    // Fog: put back EXACTLY the device's pre-draw value (L3 first), through
    // all three layers. The draw forces FOGENABLE off via pipeDeviceStateSet
    // (water_upload.cpp); an L1-only restore cannot repair the device — the
    // L1-no-op/device-drift pair is what left [WaterDraw] ... fog=1 while the
    // code intended fog-off. L3 (raw device capture) is the ground truth for
    // "what the frame had"; L2 then L1 only cover a failed device Get.
    DWORD fogBack;
    if(s->dev.fogEnable == 0 || s->dev.fogEnable == 1)
        fogBack = s->dev.fogEnable;
    else if(s->drv.fogEnable == 0 || s->drv.fogEnable == 1)
        fogBack = s->drv.fogEnable;
    else
        fogBack = s->fog ? 1u : 0u;
    pipeDeviceStateSet(D3DRS_FOGENABLE, fogBack);
    pipeDeviceStateSet(D3DRS_ZENABLE,
        ResolveWaterRestore(s->drv.zEnable, s->dev.zEnable,
                            s->zTest ? TRUE : FALSE, 0, 1));
    pipeDeviceStateSet(D3DRS_ZWRITEENABLE,
        ResolveWaterRestore(s->drv.zWrite, s->dev.zWrite,
                            s->zWrite ? TRUE : FALSE, 0, 1));
    // Alpha-test trio: the draw does not author it, but the scene/depth copies
    // that run just before it juggle raw state, so an L1-only restore could
    // leave the device on a copy's values and poison every later alpha cutout.
    pipeDeviceStateSet(D3DRS_ALPHATESTENABLE,
        ResolveWaterRestore(s->drv.alphaTest, s->dev.alphaTest, TRUE, 0, 1));
    pipeDeviceStateSet(D3DRS_ALPHAFUNC,
        ResolveWaterRestore(s->drv.alphaFunc, s->dev.alphaFunc,
                            (DWORD)D3DCMP_GREATEREQUAL, 1, 8));
    pipeDeviceStateSet(D3DRS_ALPHAREF,
        ResolveWaterRestore(s->drv.alphaRef, s->dev.alphaRef, 1, 0, 255));
}

void waterPipe_init(void)
{
    g_waterParallaxActive = false;
    s_pendingWaterValid = false;
    g_waterTime = 0.0f;
    if(waterLegacyFaithful() && dbglog_first("LegacyFaithful_water"))
        dbglog("[LegacyFaithful] water gates active");
}

// [Water] shoreline/water depth-copy receipt (issue-ranking §2 #9: no sky/sun
// reflection, hard horizon). Reads the ACTUAL bound PS constants after
// WaterSetDrawState — c8.z = clipPlanes.z (depth copy live/presented) and
// c16.w = reflMix (global reflection lobe weight). Caller gates on
// dbglog_throttle (2s window, first draw emits) so the slow raw-device Gets
// never run per flush.
static void WaterLogDepthReceipt(bool depthValid)
{
    if(!g_d3dDevice) return;
    float clip[4] = {0.0f, 0.0f, depthValid ? 1.0f : 0.0f, 0.0f};
    float fx[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    // Keep the pre-seeded fallbacks if either Get fails (no garbage read).
    if(FAILED(g_d3dDevice->GetPixelShaderConstantF(8, clip, 1)))
        clip[2] = depthValid ? 1.0f : 0.0f;
    if(FAILED(g_d3dDevice->GetPixelShaderConstantF(16, fx, 1)))
        fx[3] = 0.0f;
    // src= is the depth-source semantics behind c8.z (0/1/2, see
    // g_waterDepthSrc): "prepass" = PARTIAL coverage (the shader clamps it).
    static const char *const srcName[3] = { "none", "intz", "prepass" };
    int src = g_waterDepthSrc;
    if(src < 0 || src > 2) src = 0;
    dbglog("[Water] depthValid=%d src=%s clipZ=%.0f reflMix=%.2f",
           depthValid ? 1 : 0, srcName[src], clip[2], fx[3]);
}

void waterPipe_setRenderState(void)
{
    // Reset first — only set true after every setup step succeeded, so callers
    // can trust the flag as "water pipe fully bound this draw".
    g_waterParallaxActive = false;

    // F20-F25 (legacyFaithful): skip the whole replacement water pipeline
    // (state snapshot, scene/depth copies, procedural detail/foam textures,
    // body classification, our VS/PS shading). The flag stays false so the
    // caller falls through to the game's original water draw.
    if(waterLegacyFaithful()) return;

    // Nothing to draw (PERF8 visibility gate): an empty flush emits no
    // primitives, so every pass below (device sync, scene/depth copies,
    // texture ensures, classify) would run for nothing. Bail before touching
    // the device; main.cpp then hands the empty buffer to the vanilla draw.
    if(TempBufferVerticesStored == 0 || TempBufferIndicesStored == 0) return;

    SyncDevice();
    // Heal a snapshot left pending by an aborted previous draw (fault between
    // set and the post-draw restore, or a re-entrant call) before capturing a
    // new one. Runs after SyncDevice so the device pointer is current; no-op
    // when nothing is pending.
    if(s_pendingWaterValid){
        if(g_d3dDevice)
            waterPipe_restoreRenderState();
        else
            s_pendingWaterValid = false;   // device gone: nothing to put back
    }
    if(!g_d3dDevice) return;
    void *ps = waterPipe_pixelShader();
    if(!config || !config->waterParallaxEnable || !ps || !Water_VS) return;
    if(g_d3dDevice->TestCooperativeLevel() != D3D_OK){
        if(dbglog_throttle("water_lost"))
            dbglog("[water] device not OK, falling back to original draw");
        return;
    }

    // Quality tier 0-3: gates cost inside the shader (uniform branch on
    // c11.x) AND the scene/depth copies here — those only run at tier >= 2.
    // F24 (legacyFaithful): no quality tier selection (head gate already
    // returns; defence in depth keeps the tier at 0).
    int tier = waterLegacyFaithful() ? 0 : config->waterQuality;
    if(tier < 0) tier = 0;
    if(tier > 3) tier = 3;
    bool needRT = (tier >= 2);

    D3DVIEWPORT9 vp = {0};
    if(FAILED(g_d3dDevice->GetViewport(&vp))) return;
    if(vp.Width < 1 || vp.Height < 1) return;

    // The copies below capture the bound RT. Only do that for the real screen
    // pass: under a reflection / sub-render viewport the RT is a small
    // off-screen surface, and copying it would both refract the wrong image
    // and key the RT pool to those dims. Tier 0/1 copies nothing, so the
    // shading-only path is left alone.
    if(needRT && !ScreenSizedTarget(vp)){
        if(dbglog_throttle("water_offscreen"))
            dbglog("[water] skip copies: viewport %ux%u / RT0 is not the screen", vp.Width, vp.Height);
        return;
    }

    // Copy scene for refraction (tier >= 2 only)
    if(needRT){
        EnsureSceneTexture(vp.Width, vp.Height);
        if(!g_sceneTexture){
            // No refraction RT — bail BEFORE touching any shader/render state;
            // the hook falls through to the original water draw.
            if(dbglog_throttle("water_nort"))
                dbglog("[water] refraction RT unavailable (%ux%u)", vp.Width, vp.Height);
            return;
        }
        CopySceneToTexture(vp);
    }

    // Copy scene depth (INTZ -> R32F) for depth-based shore blending /
    // translucency (tier >= 2 only — this is the expensive helper). Deduped
    // per render frame: see the cadence key comment at the statics.
    bool depthValid = false;
    g_waterDepthSampleTex = NULL;
    g_waterDepthSrc = 0;
    if(needRT){
        EnsureDepthTexture(vp.Width, vp.Height);
        if(g_depthTexture){
            // The helper owns its RT/DS surfaces on every path (exact incoming
            // DS re-bound at the end) and unbinds INTZ from s0 before that
            // rebind, so no DepthHook_Suspend/Restore bracket is needed here:
            // Suspend unbinds the DS first, which would make the helper's
            // oldDS check fail and disable depth shading, and Restore would
            // put back the cached game DS instead of the live INTZ one.
            //
            // Per-frame cadence (PERF8): the water draw never writes depth
            // (ZWRITEENABLE false below), so the INTZ contents behind the same
            // screen RT / DS / viewport are identical for every water flush in
            // one render frame -- a repeated copy would be a fullscreen pass
            // plus an RT switch for byte-identical data. Only a SUCCESSFUL copy
            // arms the key; any change of frame, target or viewport (and device
            // loss / RT release, via InvalidateDepthCopy) re-copies. This
            // replaces the old per-flush copy: its "second flush sees the
            // first flush's water" rationale cannot hold because water never
            // writes depth.
            RwUInt32 frame = RWSRCGLOBAL(renderFrame);
            IDirect3DSurface9 *rt0 = nullptr, *ds = nullptr;
            g_d3dDevice->GetRenderTarget(0, &rt0);
            g_d3dDevice->GetDepthStencilSurface(&ds);
            bool sameCopy = frame == s_depthCopyFrame &&
                            vp.Width == s_depthCopyW && vp.Height == s_depthCopyH &&
                            rt0 == s_depthCopyRT && ds == s_depthCopyDS &&
                            g_depthTexture == s_depthCopyTex;
            if(sameCopy){
                depthValid = true;   // this frame's copy is still live
            }else{
                depthValid = PostFX_CopyDepthToTexture(g_depthTexture, g_depthWidth, g_depthHeight);
                if(depthValid){
                    s_depthCopyFrame = frame;
                    s_depthCopyW = vp.Width; s_depthCopyH = vp.Height;
                    s_depthCopyRT = rt0; s_depthCopyDS = ds;
                    s_depthCopyTex = g_depthTexture;
                }else{
                    InvalidateDepthCopy();
                }
                // The depth-copy helper juggles RT/DS/raw states — flush RW's
                // render state cache so every RwRenderStateSet below re-applies
                // from scratch.
                _rwD3D9RenderStateFlushCache();
            }
            if(rt0) rt0->Release();
            if(ds) ds->Release();
        }
        if(depthValid){
            g_waterDepthSampleTex = g_depthTexture;
            // Source semantics (receipt src=, shader c8.z): the copy helper
            // silently sources the PARTIAL prepass when INTZ is gone — a
            // successful copy is not proof of full coverage.
            g_waterDepthSrc = WaterClassifyDepthSrc();
        }else if(g_ssaoDepthTex){
            // Fallback: the depth-prepass R32F alias (quarter-res, PARTIAL
            // coverage - PBR meshes only) or an INTZ alias published by
            // postfx. Better than no depth for shore/thickness; UV is
            // screen-space so size mismatch is acceptable (soft). Only a
            // literal INTZ alias is full coverage; anything else is partial
            // and the shader clamps it (WaterColumnSetup trust ramp).
            g_waterDepthSampleTex = g_ssaoDepthTex;
            g_waterDepthSrc = (g_ssaoDepthTex == g_intzTex)
                ? WaterClassifyDepthSrc() : 2;
            depthValid = true;
            if(dbglog_throttle("water_depth_fallback"))
                dbglog("[Water] depth fallback -> g_ssaoDepthTex %p src=%s (no INTZ copy)",
                       g_ssaoDepthTex, g_waterDepthSrc == 1 ? "intz" : "prepass");
        }
    }

    // Detail normal texture (procedurally generated once, mip-mapped)
    EnsureDetailNormalTex();
    // Caustic/foam tile (procedurally generated once, mip-mapped). Only the
    // M5 caustics consumer exists in this tree, so the CPU bake is gated on
    // its key: OFF = no texture, no cost (the PS caustics block is gated to 0
    // by c17.y as well).
    if(needRT && waterM5CausticsGate())
        EnsureFoamTex();

    // Sampler stages this draw can actually read (bit n = stage n): s0/s2 only
    // exist at the RT tier, s2 only with a live depth copy, s4 only when the
    // foam/caustic tile exists (tier >= 2 + caustics key). s1 (detail normals)
    // is always live. Binds and the matching restore are keyed off this mask.
    unsigned char stages = (unsigned char)((1u << 1) |
        (needRT ? (1u << 0) : 0) |
        ((needRT && depthValid) ? (1u << 2) : 0) |
        ((needRT && g_foamTex && waterM5CausticsGate()) ? (1u << 4) : 0));

    // ---- Water body classification (waterBodyClassify) ----
    // Every early-out above has passed, so this draw WILL run with our
    // shaders. Writing bodyType/blend into the Im3D vertex NORMAL channel any
    // earlier could reach the vanilla fall-through draw in main.cpp, which
    // must see pristine normals. OFF: the classify is skipped, VS c10.x = 0
    // zeroes TEXCOORD5 and c14/c15 upload all-zero -> WaterBodyContract's
    // all-zero mag gate pins every body scale to 1.0 (vanilla identity).
    //
    // Tier 0 is NOT a second skip case (PA5 #14 tier-0 premise REJECTED after
    // verification): the body contract changes the PS output at EVERY tier
    // in all three style entry points. B.norm scales the normal strength
    // ("strength = waterParams.x * B.norm * ..." in WaterXbox/WaterIV/WaterV),
    // B.opac is handed to WaterSplitLobes, and B.interior runs through
    // WaterApplyInterior (gated only by the volume key, not by tier). Only
    // foam / SSS / sun pierce are tier-gated. Skipping the pass at tier 0
    // would silently drop the body look, so only the INI key disables it
    // (correctness beats the per-vertex saving).
    // F25 (legacyFaithful): never classify/mutate the game's vertex NORMAL
    // lane (defence in depth; the head gate already returned).
    bool bodyOn = (config->waterBodyClassify && !waterLegacyFaithful()) ? WbClassifyFlush() : false;

    // Delta time
    LARGE_INTEGER now = {0};
    QueryPerformanceCounter(&now);
    static LARGE_INTEGER lastTime = {0};
    static double perfFreqInv = 0.0;
    if(perfFreqInv == 0.0){
        LARGE_INTEGER freq = {0}; QueryPerformanceFrequency(&freq);
        // Guard the division: a zero/unsupported counter would give inf and
        // re-enter this init every frame. 1e-7 (~10 MHz) keeps it finite.
        perfFreqInv = freq.QuadPart > 0 ? 1.0 / (double)freq.QuadPart : 1e-7;
    }
    if(lastTime.QuadPart == 0) lastTime = now;
    g_waterTime += (float)((double)(now.QuadPart - lastTime.QuadPart) * perfFreqInv);
    lastTime = now;

    // ---- state-owning section: snapshot on the stack, fence with SEH ----
    // Capture BEFORE the first mutation. POD locals only (C2712); `committed`
    // is volatile because it is written in __try and read in __finally (MSVC
    // SEH register-caching rule). On success the snapshot is published for the
    // post-draw waterPipe_restoreRenderState; on any fault (or a future early
    // bail) the __finally puts the stack copy back here, immediately.
    WaterDrawState saved;
    CaptureWaterDrawState(&saved);
    saved.stages = stages;   // publish what the draw will bind before mutating
    volatile bool committed = false;
    __try {
        WaterSetDrawState(vp, ps, needRT, depthValid, tier, bodyOn, stages);
        s_pendingWater = saved;
        g_waterParallaxActive = true;   // main.cpp only draws when this is set
        s_pendingWaterValid = true;     // pairing token: published last
        committed = true;
    } __finally {
        // Runs on EVERY exit, fault included: a failed setup restores the
        // frame's state instead of leaking half-configured state forever.
        if(!committed)
            RestoreWaterDrawState(&saved);
    }
    // Shoreline/water receipt: only after a committed bind, throttled 2s
    // (first draw emits), reading the device's actual bound state.
    if(committed && dbglog_throttle("water_receipt"))
        WaterLogDepthReceipt(depthValid);
    if(committed && dbglog_throttle("water_draw")){
        int style = WaterShaderStyle(ps);
        DWORD fogDev = 0;
        if(g_d3dDevice) g_d3dDevice->GetRenderState(D3DRS_FOGENABLE, &fogDev);
        dbglog("[WaterDraw] vp=%ux%u v=%u i=%u tier=%d depth=%d dsrc=%d body=%d style=%d stages=0x%02X rt=%d fog=%lu",
               (unsigned)vp.Width, (unsigned)vp.Height,
               (unsigned)TempBufferVerticesStored, (unsigned)TempBufferIndicesStored,
               tier, depthValid ? 1 : 0, g_waterDepthSrc, bodyOn ? 1 : 0, style,
               (unsigned)stages, needRT ? 1 : 0, (unsigned long)fogDev);
    }
}

void waterPipe_restoreRenderState(void)
{
    // Restore exactly what was saved: the validity token is the pairing, NOT
    // g_waterParallaxActive (a config/debug-menu change mid-draw could flip
    // that flag and strand the snapshot forever).
    if(!s_pendingWaterValid) return;
    RestoreWaterDrawState(&s_pendingWater);
    s_pendingWaterValid = false;
    g_waterParallaxActive = false;
}
