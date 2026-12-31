// water_upload.cpp - shader-constant upload: constant cache, WaterSetVS/PS,
// fingerprint, WaterSetDrawState (split from waterPipe.cpp).
#include "water_shared.h"


// ---- Per-frame shader-constant upload cache ----
// WaterSetDrawState re-sends ~19 PS + 7 VS constant blocks on EVERY water
// flush, most of them frame-invariant (timecycle colours, style presets,
// screen size, clip planes, feature gates; only the time-carrying blocks
// really change per flush). Each block is keyed on the render-frame counter
// plus a config/draw fingerprint AND byte-compared against the last upload:
// an unchanged block is skipped because the device already holds those exact
// bytes. Water flushes are consecutive within the frame's water pass, so a
// same-frame reuse cannot see another lane's clobber; a new frame always
// re-uploads. Invalidated on device change / shutdown.
// `count` is the D3D9 constant-COUNT argument, i.e. the number of 4-float
// vector REGISTERS the upload copies (RwD3D9Set*ShaderConstant forwards it
// straight to Set*ShaderConstantF). Each cache slot holds up to 4 registers
// (16 floats) and compare/copy/scan operate on count*4 floats so multi-
// register blocks (the 4-register WVP / world matrices) are fully covered.
struct WaterConstCacheEntry {
    bool valid;
    unsigned int frame;
    unsigned int key;
    int count;              // float4 register count, 1..WATER_CONST_MAX_REGS
    float values[16];       // WATER_CONST_MAX_REGS float4 registers
};
#define WATER_PS_CONST_REGS 23   // c0..c22 (c19-c22 = resolved style profile)
#define WATER_VS_CONST_REGS 13   // c0..c12
#define WATER_CONST_MAX_REGS 4   // values[16] / 4 floats per register
#define WATER_CONST_FLOATS_PER_REG 4
static WaterConstCacheEntry s_waterPsConst[WATER_PS_CONST_REGS];
static WaterConstCacheEntry s_waterVsConst[WATER_VS_CONST_REGS];
static unsigned int s_waterConstUploads = 0;
static unsigned int s_waterConstReused = 0;

// Depth-source semantics for the s2 sample (defined in waterPipe.cpp):
// 0 = none, 1 = full INTZ (full coverage), 2 = PARTIAL prepass (PBR meshes
// only, clear = far - the shader clamps it). Uploaded as c8.z so
// Water_Parallax.hlsl can trust full depth and clamp partial depth.
extern int g_waterDepthSrc;

void InvalidateWaterConstCache(void)
{
    for(int i = 0; i < WATER_PS_CONST_REGS; i++) s_waterPsConst[i].valid = false;
    for(int i = 0; i < WATER_VS_CONST_REGS; i++) s_waterVsConst[i].valid = false;
    s_waterConstUploads = s_waterConstReused = 0;
}

// 0xC170C4 normally holds NULL or a real RwCamera*. Corrupted runs leave float

// 0.0004f bits there (pointer value 0x39D1B717, (p & 3) == 3) which passes a
// plain null check and AVs on the first field read (mov eax,[eax+4] ->
// [0x39D1B71B], symbolized waterPipe_setRenderState+0x432). A real RwCamera*
// is always 4-byte aligned and never inside the first page; no module
// range-check — the camera lives in game/heap memory.
static bool waterCamUsable(const RwCamera *p)
{
    return p != NULL && ((uintptr_t)p & 3) == 0 && (uintptr_t)p >= 0x10000;
}

// Timecycle values are stored as floats but come from 0-255 DAT columns;
// accept either scale. (Sky colours are shorts 0-255.)
static inline float tc01(float v)
{
    // NaN -> 0 before the thresholds: the comparisons below are false for NaN,
    // so it would otherwise pass straight through to the upload (SM3.0 NaN
    // propagates as black). Infinities fall through the clamps below.
    if(v != v) v = 0.0f;
    float s = v > 1.5f ? v * (1.0f / 255.0f) : v;
    if(s < 0.0f) s = 0.0f;
    if(s > 1.0f) s = 1.0f;
    return s;
}

static inline float satf(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// ============================================================
// Minimum body luminance (defect: big black blotches on the water at night /
// in shadow)
// ============================================================
// The water body is waterCol * WaterBodyLight(): at night the timecycle
// ambient can be 0 and the sky-luminance share is tiny, so a body colour that
// is already near black (a timecyc water column of 0, or a waterDeep*/
// waterShallow* override of 0) multiplies out to pure black and the water plane
// draws as black triangles over the scene. The floors below are applied to the
// SOURCE values inside WaterSetDrawState, i.e. BEFORE they reach WaterSetPS and
// therefore before the byte-keyed constant cache stores them: the cache only
// ever holds exactly the bytes the device gets. They are compile-time
// constants, so WaterConstFingerprint needs no extra input (the fingerprint
// gates the values; the byte compare inside WaterConstReuse still catches every
// value change, timecyc included).
//
// 2% luminance (Rec.709 -- the same weights the sky luma/day factor use) is
// ~5/255: reads as a dark grey body tint, never as a lit patch. It is a no-op
// at the shipped defaults: with waterUseTimecycle=1 (default) SA's own
// *0.65 + 0.27 water quirk keeps the body at >= 0.27, and every shipped style
// preset keeps the reflection strength at >= 0.55.
static const float WATER_BODY_LUMA_FLOOR = 0.02f;
// Reflection lobe floor: reflection strength is the other term that can be
// driven to 0 (INI 0, or a style preset multiplying a small base). Same 2%,
// applied to the RESOLVED strength after the style preset.
static const float WATER_REFL_STRENGTH_FLOOR = 0.02f;
// Ambient floor for the water light: one 8-bit timecyc step (ambient columns
// arrive as 0-255 / 255). Ambient is the only light the body gets at night, so
// it must never be exactly 0.
static const float WATER_AMBIENT_EPS = 1.0f / 255.0f;

// Rec.709 luma of a colour triple.
static inline float ColourLuma(float r, float g, float b)
{
    return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

// Lift a colour triple by one uniform offset until its luma reaches `floor`.
// A uniform lift keeps the channel ratios (hue) instead of clamping every
// channel on its own. Channels are sanitised first: in SM3.0 a NaN propagates
// to black, which is exactly the defect being fixed, so NaN -> 0 and the
// result is clamped to [0,1].
static inline void FloorColourLuma(float &r, float &g, float &b, float floor)
{
    if(r != r) r = 0.0f;
    if(g != g) g = 0.0f;
    if(b != b) b = 0.0f;
    r = satf(r); g = satf(g); b = satf(b);
    float luma = ColourLuma(r, g, b);
    if(luma >= floor) return;           // above the floor: exact value kept
    float lift = floor - luma;
    r = satf(r + lift);
    g = satf(g + lift);
    b = satf(b + lift);
}

// Finite test matching main_config's ivFinite (NaN and +-Inf both fail).
static inline bool WaterFiniteF(float v)
{
    return v == v && v <= 3.402823466e+38f && v >= -3.402823466e+38f;
}

// Finite-or-default guard for config/camera-sourced scalars. The INI reader
// rejects non-finite values, but the config struct also has debug-menu and
// direct writers; a NaN/Inf that reaches SM3.0 renders black or saturates.
// Valid finite values pass through untouched.
static inline float WaterFiniteOr(float v, float fallback)
{
    return WaterFiniteF(v) ? v : fallback;
}

// true => the identical block is already in the device for this key, caller
// skips the upload. Mirrors buildingPipe's bldConstReuse: frame + fingerprint
// + exact source bytes, so a per-flush varying value still uploads.
static bool WaterConstReuse(WaterConstCacheEntry *cache, int reg,
                            unsigned int frame, unsigned int key,
                            const float *values, int count)
{
    // `count` is a float4 register count: the device upload reads count*4
    // floats, so the cache compare/copy/finite-scan must cover the same block.
    // (The old count*sizeof(float) byte compares only covered the first row of
    // a multi-register upload -- the 4-register WVP block compared 4 of 16
    // floats -- and could call a changed block a reuse.) Single-register calls
    // (count == 1 -> 4 floats) keep their previous cadence.
    if(!cache || !values || reg < 0 || count <= 0 ||
       count > WATER_CONST_MAX_REGS)
        return false;
    const int floats = count * WATER_CONST_FLOATS_PER_REG;
    WaterConstCacheEntry &e = cache[reg];
    if(e.valid && e.frame == frame && e.key == key && e.count == count &&
       memcmp(e.values, values, (size_t)floats * sizeof(float)) == 0){
        s_waterConstReused++;
        return true;
    }
    // Bounded receipt (one line per 2 s throttle window) for a non-finite
    // value actually reaching the device: SM3.0 turns NaN/Inf into black or
    // a saturated fragment. Callers keep their own NaN floors; this catches
    // anything that slips past them (INI "nan"/"inf" through std::stof, a
    // corrupt timecycle column, or a future unguarded constant). Detection
    // only -- the uploaded bytes are unchanged. Scans every float of the
    // register block, not just the first component of the first register.
    for(int i = 0; i < floats; i++){
        if(!WaterFiniteF(values[i])){
            if(dbglog_throttle("WaterUp"))
                dbglog("[WaterUp] non-finite %s c%d[%d]=%g frame=%u",
                       cache == s_waterPsConst ? "PS" : "VS", reg, i,
                       (double)values[i], frame);
            break;
        }
    }
    e.valid = true;
    e.frame = frame;
    e.key = key;
    e.count = count;
    memcpy(e.values, values, (size_t)floats * sizeof(float));
    s_waterConstUploads++;
    return false;
}

static inline void WaterSetVS(int reg, const float *v, int count,
                              unsigned int frame, unsigned int key)
{
    // Bounds: `count` is a float4 register count. Clamp to the cache slot
    // (4 registers / 16 floats) AND to the remaining VS register file so
    // neither the cache copy nor the D3D upload can read past the block.
    // Every current call is count 1 or 4 (reg 0/4, or 8..12), within bounds.
    if(!v || reg < 0 || reg >= WATER_VS_CONST_REGS || count <= 0) return;
    if(count > WATER_CONST_MAX_REGS) count = WATER_CONST_MAX_REGS;
    if(reg + count > WATER_VS_CONST_REGS) count = WATER_VS_CONST_REGS - reg;
    if(count <= 0) return;
    if(!WaterConstReuse(s_waterVsConst, reg, frame, key, v, count))
        RwD3D9SetVertexShaderConstant(reg, v, count);
}

static inline void WaterSetPS(int reg, const float *v, int count,
                              unsigned int frame, unsigned int key)
{
    // Same register-count contract/bounds as WaterSetVS.
    if(!v || reg < 0 || reg >= WATER_PS_CONST_REGS || count <= 0) return;
    if(count > WATER_CONST_MAX_REGS) count = WATER_CONST_MAX_REGS;
    if(reg + count > WATER_PS_CONST_REGS) count = WATER_PS_CONST_REGS - reg;
    if(count <= 0) return;
    if(!WaterConstReuse(s_waterPsConst, reg, frame, key, v, count))
        RwD3D9SetPixelShaderConstant(reg, v, count);
}

// Fingerprint of everything that selects or gates the constant values this
// flush uploads (draw tier, config keys, override mask, texture availability,
// target). Combined with the render-frame counter it is the cache's dirty key;
// the byte compare inside WaterConstReuse stays authoritative for the values.
static unsigned int WaterConstFingerprint(const D3DVIEWPORT9 &vp, int tier,
                                          bool needRT, bool depthValid,
                                          bool bodyOn, unsigned char stages,
                                          int style)
{
    unsigned int fp = 2166136261u;   // FNV-1a
    #define WF_MIX(v) (fp = (fp ^ (unsigned int)(v)) * 16777619u)
    WF_MIX(tier);
    WF_MIX(stages);
    WF_MIX(needRT);
    WF_MIX(depthValid);
    // Depth-source semantics (0 none / 1 intz full / 2 prepass partial): c8.z
    // and the s2 filter mode both change with it, so the cache must re-key.
    WF_MIX(g_waterDepthSrc);
    WF_MIX(bodyOn);
    WF_MIX(vp.Width);
    WF_MIX(vp.Height);
    WF_MIX((unsigned int)(uintptr_t)RWSRCGLOBAL(curCamera));
    // The EFFECTIVE style (WaterShaderStyle of the bound entry), not the INI
    // value: a fallback entry uploads its own style's preset/profile.
    WF_MIX(style);
    // Step 3: the c19-c22 profile upload depends on the override mask too --
    // a menu/INI override toggle must re-key the cache even when every other
    // gate is unchanged (the byte compare still catches value-only edits).
    WF_MIX(config ? config->waterOverrides.mask : 0u);
    WF_MIX(config ? config->waterUseTimecycle : 0);
    WF_MIX(config ? config->waterBodyClassify : 0);
    WF_MIX(config ? config->waterRefractionValid : 0);
    WF_MIX(config ? config->waterSss : 0);
    WF_MIX(config ? config->waterVolume : 0);
    WF_MIX(config ? config->waterShoreFoam : 0);
    WF_MIX((unsigned int)waterM5CausticsGate());
    WF_MIX(g_waterFresnelSplit);
    WF_MIX(g_detailTexHasMips);
    WF_MIX(g_foamTexHasMips);
    WF_MIX(g_foamTex != nullptr);
    // The body-luminance / reflection / ambient floors (WATER_*_FLOOR,
    // WATER_AMBIENT_EPS) are compile-time constants applied to the source
    // values before WaterSetPS: they add no input here, and the byte compare
    // inside WaterConstReuse still sees every floored value.
    #undef WF_MIX
    return fp;
}

static void WaterConstLog(void)
{
    static unsigned int throttle = 0;
    if(++throttle % 600 != 0) return;
    dbglog("[water] const frame=%u uploaded=%u reused=%u",
           (unsigned int)RWSRCGLOBAL(renderFrame),
           s_waterConstUploads, s_waterConstReused);
    s_waterConstUploads = s_waterConstReused = 0;
}

// State-owning body of the water draw, split out of waterPipe_setRenderState
// so that function can fence the WHOLE section with one __try/__finally and
// restore its stack snapshot on any fault. Saves nothing itself: the caller
// captured the frame state before the call and owns the restore.
void WaterSetDrawState(const D3DVIEWPORT9 &vp, void *ps, bool needRT, bool depthValid, int tier, bool bodyOn, unsigned char stages)
{
    // F21-F23 (legacyFaithful, docs/reports/legacy-faithful-plan.md §2.2):
    // call site is already unreachable under waterPipe_setRenderState's head
    // gate; defence in depth so no water VS/PS, Gerstner wave uniform or
    // timecycle colour/alpha can ever be uploaded.
    if(config && config->legacyFaithful != 0) return;

    // Hardening: every constant below reads config; the caller already gates
    // on config/ps/Water_VS/device, but bail safely before any shader or
    // device mutation if this entry is ever reached with a null dependency.
    if(!config || !ps || !Water_VS || !g_d3dDevice) return;
    // Out-of-range tier guard (caller clamps 0..3; defence in depth so c11.x
    // and the blend selection can never see a stray value).
    if(tier < 0) tier = 0;
    if(tier > 3) tier = 3;

    // The style whose ENTRY is bound: the INI style when its CSO loaded, the
    // fallback entry's style otherwise (see WaterShaderStyle). Every style
    // constant below follows this, keeping entry + preset + profile coherent.
    const int style = WaterShaderStyle(ps);
    // Constant-cache key for this flush (see the cache comment at the statics).
    const unsigned int wcFrame = (unsigned int)RWSRCGLOBAL(renderFrame);
    const unsigned int wcKey = WaterConstFingerprint(vp, tier, needRT, depthValid,
                                                     bodyOn, stages, style);

    // Set shaders
    RwD3D9SetVertexShader(Water_VS);
    RwD3D9SetPixelShader(ps);

    // ---- Water vertex format (FVF) ----
    // The draw in main_scene.cpp is a DIRECT DrawIndexedPrimitiveUP on the
    // game's raw TempVertexBuffer (RwIm3DVertex: pos f32x3, normal f32x3,
    // COLOR D3DCOLOR, uv f32x2 = 36 bytes), NOT the vanilla
    // RwIm3DTransform/RwIm3DRenderIndexedPrimitive path that established the
    // Im3D vertex format. Nothing else sets the FVF for this draw: the pass
    // right before the water hook is the cloud/corona Im2D flush, which
    // leaves FVF 0x144 (XYZRHW|DIFFUSE|TEX1, 28-byte layout) on the device,
    // and the scene/depth copies inside this very hook (PostFX /
    // PostFX_CopyDepthToTexture -> RwIm2DRenderIndexedPrimitive) re-clobber
    // it again. Water_VS then reads POSITION as the 2D FVF layout and
    // COLOR0 from the wrong byte offset (the body-classification normal
    // floats) -> vtxA ~0.24 -> bodyT collapses -> the shader outputs the
    // refracted scene copy (sand/seabed) and the water plane looks absent
    // ("walk through it"/"sand to the horizon"). Bind the FVF that matches
    // both the TempVertexBuffer layout and Water_VS/Water_Parallax VS_INPUT
    // (POSITION xyz, NORMAL xyz, COLOR0, TEXCOORD0). Stride passed by the
    // draw call is sizeof(RwIm3DVertex)=36, exactly 0x152's packed size.
    // WaterDrawState snapshots the incoming FVF/declaration and
    // RestoreWaterDrawState puts it back.
    {
        const DWORD waterFvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1;
        RwD3D9SetFVF(waterFvf);
        g_d3dDevice->SetFVF(waterFvf);
    }

    // VS constants
    float wvp[16];
    // Water TempBuffer verts are world-space (identity world uploaded at VS c4
    // below), but _rwD3D9VSGetComposedTransformMatrix composes with
    // D3D9ActiveTransform — the world matrix left set by the last building/
    // vehicle atomic draw (rpworld.h: "Call SetActiveWorldMatrix before...").
    // That stale world displaces the water quads by a random object's
    // transform (quads land over land/props) and disagrees with the identity
    // world used for worldPos/viewDir. Null it for the compose only, then
    // restore. D3D9Transform itself is untouched on the NULL path. It gets its
    // own SEH fence too: this is a save/restore pair, and a fault in the
    // compose used to strand D3D9ActiveTransform NULL.
    extern RwMatrix *&D3D9ActiveTransform;
    RwMatrix *savedWorldM = D3D9ActiveTransform;
    __try {
        D3D9ActiveTransform = NULL;
        _rwD3D9VSGetComposedTransformMatrix(wvp);
    } __finally {
        D3D9ActiveTransform = savedWorldM;
    }
    WaterSetVS(0, wvp, 4, wcFrame, wcKey);

    float world[16] = {0};
    world[0] = world[5] = world[10] = world[15] = 1.0f;
    WaterSetVS(4, world, 4, wcFrame, wcKey);

    RwV3d camPos = {0, 0, 0};
    // Hardened: alignment/wild check first, then SEH around the FIRST deref
    // chain (camera -> frame -> LTM -> pos) so a corrupted-but-aligned camera
    // object fails open to {0,0,0} instead of AVing. POD locals only (C2712).
    // 0xC170C4 is unreliable (docs: "normally holds NULL"; corrupted runs leave
    // float bits there) — second source: Scene.camera, the camera RW is
    // actually rendering the scene with (gta.h GlobalScene).
    RwCamera *wcam = ccamera;
    if(!waterCamUsable(wcam))
        wcam = Scene.camera;
    if(waterCamUsable(wcam)){
        InterlockedIncrement(&g_guardDepth);
        __try {
            RwFrame *camFrame = RwCameraGetFrame(wcam);
            if(camFrame){
                RwMatrix *camLTM = RwFrameGetLTM(camFrame);
                if(camLTM)
                    camPos = camLTM->pos;
            }
        } __except(EXCEPTION_EXECUTE_HANDLER){
            if(dbglog_throttle("water_camav"))
                dbglog("[water] camera frame/LTM fault code=0x%08X p=%p -> pos=0",
                       GetExceptionCode(), wcam);
            camPos.x = camPos.y = camPos.z = 0.0f;
        }
        InterlockedDecrement(&g_guardDepth);
    }
    // Finite guard: the LTM pos can be NaN/Inf on a corrupted camera frame
    // (the SEH only catches AVs). Non-finite -> 0, valid values untouched.
    if(!WaterFiniteF(camPos.x)) camPos.x = 0.0f;
    if(!WaterFiniteF(camPos.y)) camPos.y = 0.0f;
    if(!WaterFiniteF(camPos.z)) camPos.z = 0.0f;
    const float waterTime = WaterFiniteOr(g_waterTime, 0.0f);
    float camTime[4] = {camPos.x, camPos.y, camPos.z, waterTime};
    WaterSetVS(8, camTime, 1, wcFrame, wcKey);

    // Sun direction from pDirect (directional light), matching vehiclePipe pattern
    extern RpLight *&pDirect;
    RwV3d sunDirVec = {0, 0, 0};
    if(pDirect){
        RwFrame *sunFrame = RpLightGetFrame(pDirect);
        if(sunFrame){
            RwMatrix *sunLTM = RwFrameGetLTM(sunFrame);
            if(sunLTM)
                sunDirVec = *RwMatrixGetAt(sunLTM);
        }
    }
    if(!WaterFiniteF(sunDirVec.x)) sunDirVec.x = 0.0f;
    if(!WaterFiniteF(sunDirVec.y)) sunDirVec.y = 0.0f;
    if(!WaterFiniteF(sunDirVec.z)) sunDirVec.z = 0.0f;
    float sunDirNeg[4] = {-sunDirVec.x, -sunDirVec.y, -sunDirVec.z, 1.0f};
    WaterSetVS(9, sunDirNeg, 1, wcFrame, wcKey);

    // VS c10 = (classifyGate, 0, 0, 0). .x == 1 only when the CPU classified
    // this flush's vertices (bodyData written into the Im3D NORMAL channel);
    // 0 zeroes TEXCOORD5 in Water_VS so the PS body contract pins every scale
    // to the vanilla 1.0.
    float bodyGate[4] = {bodyOn ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
    WaterSetVS(10, bodyGate, 1, wcFrame, wcKey);

    // VS c11 = (waveHeight, waveScale, waveSpeed, waveLength) and
    // VS c12 = (waveRate, 0, 0, 0). Gerstner displacement is OPT-IN:
    // waterWaveHeight defaults to 0, which keeps the water plane flat
    // (displacing it by default would cut the plane through coast/land).
    // config NULL -> height/scale/speed 0 (flat plane, neutral multipliers)
    // with the shader's own 34 m / 1.0 base shape fallback.
    float waveParams[4] = {0.0f, 0.0f, 0.0f, 34.0f};
    float waveParams2[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    if(config){
        waveParams[0] = WaterFiniteOr(config->waterWaveHeight, 0.0f);
        waveParams[1] = WaterFiniteOr(config->waterWaveScale, 1.0f);
        waveParams[2] = WaterFiniteOr(config->waterWaveSpeed, 1.0f);
        waveParams[3] = WaterFiniteOr(config->waterWaveLength, 34.0f);
        waveParams2[0] = WaterFiniteOr(config->waterWaveRate, 1.0f);
    }
    WaterSetVS(11, waveParams, 1, wcFrame, wcKey);
    WaterSetVS(12, waveParams2, 1, wcFrame, wcKey);

    // ---- Timecycle water colour / alpha + sky reflection tint ----
    // SA's CTimeCycle::m_CurrentColours carries the interpolated timecyc
    // values (timecyc per-hour/weather waterR/G/B/A + sky columns). The INI
    // waterDeep*/waterShallow* keys become optional overrides (req 4).
    float shR, shG, shB, dpR, dpG, dpB, waterAlpha;
    float skyTopP[4] = {0, 0, 0, 0};
    float skyBotP[4] = {0, 0, 0, 0};
    float lightP[4] = {0, 0, 0, 0};    // c12 = timecycle ambient rgb + sky luma
    float directP[4] = {0, 0, 0, 0};   // c13 = timecycle directional rgb + day
    {
        CColourSet &tc = CTimeCycle__m_CurrentColours;
        // Reflection tint — always timecycle: sky bottom = horizon colour
        // (grazing), sky top = zenith colour.
        skyTopP[0] = satf((float)tc.skyTopR / 255.0f);
        skyTopP[1] = satf((float)tc.skyTopG / 255.0f);
        skyTopP[2] = satf((float)tc.skyTopB / 255.0f);
        skyBotP[0] = satf((float)tc.skyBotR / 255.0f);
        skyBotP[1] = satf((float)tc.skyBotG / 255.0f);
        skyBotP[2] = satf((float)tc.skyBotB / 255.0f);

        // ---- Timecycle light (defect: night water glowed white) ----
        // Ambient/directional are ALREADY 0-1 in CColourSet (the game divides
        // the timecyc.dat columns by 255, weather.cpp blends the same way) —
        // do NOT divide again. Neither can separate day from night here: the
        // custom timecycle pins ambient near 0 and ships Dir=255 in EVERY
        // slot, so the day/night gate rides the sky luminance instead — the
        // same "sky the player sees" signal pipelinecommon's night ceiling
        // uses (gta.h CColourSet has no fog colour column; skyBot IS the
        // horizon/fog colour distant water fades into).
        // Ambient floor (WATER_AMBIENT_EPS): the only light the body gets at
        // night is this ambient plus the sky share, so an ambient of exactly 0
        // would multiply the body colour to black. fmaxf maps a NaN ambient to
        // the epsilon too (IEEE fmax returns the non-NaN operand).
        lightP[0] = fmaxf(satf(tc.ambientR), WATER_AMBIENT_EPS);
        lightP[1] = fmaxf(satf(tc.ambientG), WATER_AMBIENT_EPS);
        lightP[2] = fmaxf(satf(tc.ambientB), WATER_AMBIENT_EPS);
        float topL = 0.2126f*skyTopP[0] + 0.7152f*skyTopP[1] + 0.0722f*skyTopP[2];
        float botL = 0.2126f*skyBotP[0] + 0.7152f*skyBotP[1] + 0.0722f*skyBotP[2];
        float skyL = 0.5f * (topL + botL);
        lightP[3] = skyL;

        // Dir colour lives in Weather__Dir* (gta.h: CColourSet's +0x18 slot is
        // ambientBeforeBrightness, not the timecyc Dir column).
        // NaN-safe: weather.cpp clamps these to [0,1], but a NaN would slip
        // through satf's comparisons and render black water in SM3.0.
        float dirR = Weather__DirRed;
        float dirG = Weather__DirGreen;
        float dirB = Weather__DirBlue;
        if(dirR != dirR) dirR = 0.0f;
        if(dirG != dirG) dirG = 0.0f;
        if(dirB != dirB) dirB = 0.0f;
        directP[0] = satf(dirR);
        directP[1] = satf(dirG);
        directP[2] = satf(dirB);
        // 0 = full night (sky luma < 0.12), 1 = day (>= 0.22). Dusk/dawn ramp
        // in between and the timecycle lerp smooths it hour to hour.
        // skyL < 0.003 = timecycle not populated yet (startup frame) — same
        // no-data test pipelinecommon's night ceiling uses; treat as daylight
        // so the first frames render the authored colour instead of black.
        float dayF = (skyL - 0.12f) * (1.0f / 0.10f);
        if(skyL < 0.003f) dayF = 1.0f;
        if(dayF < 0.0f) dayF = 0.0f;
        if(dayF > 1.0f) dayF = 1.0f;
        directP[3] = dayF;

        if(config->waterUseTimecycle){
            dpR = tc01(tc.waterR);
            dpG = tc01(tc.waterG);
            dpB = tc01(tc.waterB);
            // SA's OWN water colour quirk from CWaterLevel (col = col*0.65 +
            // 0.27, water-refs.md "HD-water color quirk" 0x6E716B): lifts AND
            // desaturates the authored colour — this is what vanilla renders.
            // It replaces the old dp*2.4+0.08 boost, which over-saturated the
            // day colour into turquoise AND blew the 85/85/65 night colour out
            // to near-white ("toxic sludge"). Derived from the timecyc colour,
            // so it tracks time of day for free.
            float bR = satf(dpR * 0.65f + 0.27f);
            float bG = satf(dpG * 0.65f + 0.27f);
            float bB = satf(dpB * 0.65f + 0.27f);
            // Shallow = same body over a bright bottom: a small desaturating
            // lift off the base (NOT a second hardcoded brightness ramp), so
            // the shallow->deep step stays small enough to read as a ramp.
            shR = satf(bR + (1.0f - bR) * 0.18f);
            shG = satf(bG + (1.0f - bG) * 0.18f);
            shB = satf(bB + (1.0f - bB) * 0.18f);
            dpR = bR;
            dpG = bG;
            dpB = bB;
            waterAlpha = tc01(tc.waterA);
            if(!(waterAlpha >= 0.05f)) waterAlpha = 0.05f;
        }else{
            shR = config->waterShallowR;
            shG = config->waterShallowG;
            shB = config->waterShallowB;
            dpR = config->waterDeepR;
            dpG = config->waterDeepG;
            dpB = config->waterDeepB;
            waterAlpha = 1.0f;
        }
    }

    // Minimum body luminance (see WATER_BODY_LUMA_FLOOR): floor BOTH triples
    // after the timecycle/override branch, before they are uploaded to c3/c4.
    // Deep first -- shallow is derived from deep (lifted toward white), so
    // flooring deep first keeps shallow at or above it.
    FloorColourLuma(dpR, dpG, dpB, WATER_BODY_LUMA_FLOOR);
    FloorColourLuma(shR, shG, shB, WATER_BODY_LUMA_FLOOR);

    // ---- Style constant presets (waterStyle switches the entry + preset) ----
    // Xbox: the INI knobs verbatim (the rewritten core is user-tunable).
    // IV:   tighter Blinn glints, stronger capped reflection, distance normal
    //       fade 1 - d^2*4e-4 (water-refs.md IV section).
    // V:    watertune SpecularFalloff 1118 at low intensity, damped/flattened
    //       reflection baked in-shader (5/6 + lerp(NdotV,1,0.3)), stronger
    //       reflection preset (water-refs.md V section).
    const float iniSpecPow = WaterFiniteOr(config->waterSpecularPower, 512.0f);
    const float iniSpecInt = WaterFiniteOr(config->waterSpecularIntensity, 1.0f);
    const float iniReflStr = WaterFiniteOr(config->waterReflectionStrength, 0.55f);
    float specPow = iniSpecPow;
    float specInt = iniSpecInt;
    float reflStr = iniReflStr;
    float distFadeK = 0.0f;     // c11.y — IV distance normal fade coefficient
    float pierceScale = 0.35f;  // c11.z — tier-3 sun pierce intensity
    if(style == WATER_STYLE_IV){         // GTA IV preset
        specPow = 250.0f;
        specInt = iniSpecInt * 0.6f;
        reflStr = satf(iniReflStr * 1.6f);
        distFadeK = 4e-4f;
    }else if(style == WATER_STYLE_V){    // GTA V preset (watertune)
        specPow = 1118.0f;
        specInt = iniSpecInt * 0.3f;
        reflStr = satf(iniReflStr * 1.55f);
        pierceScale = 0.5f;
    }else if(style == WATER_STYLE_GTA5){ // dedicated GTA5 / RAGE port
        specPow = 1118.0f;                          // DEFAULT_SPECULARFALLOFF
        specInt = iniSpecInt;                       // DEFAULT_SPECULARINTENSITY
        // UNVERIFIED: RAGE's reflection rides a fresnel LUT (asset); the INI
        // strength is scaled into the same lobe range as the V preset.
        reflStr = satf(iniReflStr * 1.45f);
        pierceScale = 1.1f;                         // watertune FogPierce
    }

    // Reflection lobe floor (see WATER_REFL_STRENGTH_FLOOR), applied to the
    // RESOLVED strength so a style multiplier on a small base cannot null it.
    // The !(>=) form also maps a NaN to the floor.
    if(!(reflStr >= WATER_REFL_STRENGTH_FLOOR)) reflStr = WATER_REFL_STRENGTH_FLOOR;
    if(reflStr > 1.0f) reflStr = 1.0f;
    // Final finite guard on the resolved lobes (the INI guard already
    // rejects non-finite reads; this covers direct config writers).
    if(!WaterFiniteF(specPow)) specPow = iniSpecPow;
    if(!WaterFiniteF(specInt)) specInt = iniSpecInt;

    // PS constants — INI-driven knobs + timecycle colours.
    // waterShoreFoam gate (INI key, default 1): 0 pushes the foam band out of
    // reach. The cores window the band on timeParams.z/w, so those go to 0
    // (the band collapses to the waterline sliver); that alone is NOT enough
    // for every foam path, so the shore-coverage range (c2.w below) is pushed
    // out of reach too: shoreFade ~ 0 -> the foam term vanishes and the
    // smooth-shoreline coverage band goes with it (the documented "off"
    // behaviour). OFF = the pre-gate output.
    float foamThresh = config->waterShoreFoam ? WaterFiniteOr(config->waterFoamThreshold, 0.6f) : 0.0f;
    float foamSoft   = config->waterShoreFoam ? WaterFiniteOr(config->waterFoamSoftness, 0.2f)   : 0.0f;
    float timeP[4] = {waterTime, 1.0f, foamThresh, foamSoft};
    WaterSetPS(0, timeP, 1, wcFrame, wcKey);

    // c1 = (normalStrength, tileScale, fresnelPower, reflectionStrength)
    float waterP[4] = {WaterFiniteOr(config->waterNormalStrength, 1.0f),
                       WaterFiniteOr(config->waterTileScale, 1.0f),
                       WaterFiniteOr(config->waterFresnelPower, 5.0f), reflStr};
    WaterSetPS(1, waterP, 1, wcFrame, wcKey);

    // c2 = (specularPower, specularIntensity, translucency, shoreFadeRange)
    // waterShoreFoam gate half 2: 0 -> 1e6 m coverage range, so the coverage
    // term -> 0 (epsilon-guarded in the HLSL, no NaN). Side effect (accepted,
    // part of "off = vanilla"): the junction seam divisor uses the same
    // range, so the junction ramp is disabled too.
    float shoreRange = config->waterShoreFoam ? WaterFiniteOr(config->waterShoreFade, 2.0f) : 1.0e6f;
    float specP[4] = {specPow, specInt,
                      WaterFiniteOr(config->waterTranslucency, 1.0f), shoreRange};
    WaterSetPS(2, specP, 1, wcFrame, wcKey);

    // c3 = shallow rgb + deepRange (metres of shallow->deep ramp)
    float shallow[4] = {shR, shG, shB, 20.0f};
    WaterSetPS(3, shallow, 1, wcFrame, wcKey);

    // c4 = deep rgb + base water alpha (timecycle waterA)
    float deep[4] = {dpR, dpG, dpB, waterAlpha};
    WaterSetPS(4, deep, 1, wcFrame, wcKey);

    float invW = 1.0f / (float)(vp.Width  > 0 ? vp.Width  : 1);
    float invH = 1.0f / (float)(vp.Height > 0 ? vp.Height : 1);
    float screenP[4] = {(float)vp.Width, (float)vp.Height, invW, invH};
    WaterSetPS(5, screenP, 1, wcFrame, wcKey);
    WaterSetPS(6, sunDirNeg, 1, wcFrame, wcKey);
    // c7 = (camPosX, camPosY, camPosZ, underwaterFog) — the PS no longer
    // reads the legacy camPos xyz; .w carries INI waterUnderwaterFog (0..4,
    // 0 = off) for WaterUnderwaterVolume's Beer-Lambert density. NaN -> 1.0
    // (INI default), band [0,4] (the menu's own range).
    float uwFog = config ? config->waterUnderwaterFog : 1.0f;
    if(!(uwFog == uwFog)) uwFog = 1.0f;
    if(uwFog < 0.0f) uwFog = 0.0f;
    if(uwFog > 4.0f) uwFog = 4.0f;
    float camPosPS[4] = {camPos.x, camPos.y, camPos.z, uwFog};
    WaterSetPS(7, camPosPS, 1, wcFrame, wcKey);

    float nearClip = 0.5f, farClip = 1000.0f;
    // Hardened: same usability check + SEH for the clip-plane deref chain
    // (fresh load of 0xC170C4, matching the original double-read semantics).
    RwCamera *wcamClip = ccamera;
    if(!waterCamUsable(wcamClip))
        wcamClip = Scene.camera;
    if(waterCamUsable(wcamClip)){
        InterlockedIncrement(&g_guardDepth);
        __try {
            nearClip = RwCameraGetNearClipPlane(wcamClip);
            farClip = RwCameraGetFarClipPlane(wcamClip);
        } __except(EXCEPTION_EXECUTE_HANDLER){
            if(dbglog_throttle("water_camav"))
                dbglog("[water] camera clip fault code=0x%08X p=%p -> defaults",
                       GetExceptionCode(), wcamClip);
            nearClip = 0.5f;
            farClip = 1000.0f;
        }
        InterlockedDecrement(&g_guardDepth);
    }
    // Non-finite clip planes/camera scalars fall back to the defaults above.
    if(!WaterFiniteF(nearClip)) nearClip = 0.5f;
    if(!WaterFiniteF(farClip)) farClip = 1000.0f;
    // c8 = (nearClip, farClip, depthSrc, refractScale) — depthSrc 0 = none,
    // 1 = full INTZ window-z (full scene coverage), 2 = PARTIAL prepass
    // (quarter-res, PBR meshes only, clear = far). Water_Parallax.hlsl trusts
    // 1 as full-screen depth and clamps 2 per-pixel (WaterColumnSetup trust
    // ramp); a plain depthValid=1 for the prepass source is what produced the
    // flat navy wedge / crisp polygon patches / speckle.
    float depthSrcCode = 0.0f;
    if(depthValid){
        int src = g_waterDepthSrc;
        if(src < 1 || src > 2) src = 1;   // unlabelled live copy -> full
        depthSrcCode = (float)src;
    }
    float clipP[4] = {nearClip, farClip, depthSrcCode,
                      WaterFiniteOr(config->waterParallaxScale, 1.0f)};
    WaterSetPS(8, clipP, 1, wcFrame, wcKey);

    WaterSetPS(9, skyTopP, 1, wcFrame, wcKey);
    WaterSetPS(10, skyBotP, 1, wcFrame, wcKey);

    // c11 = (qualityTier, distFadeK, sunPierceScale, fresnelSplitFlag)
    // The flag drives the composite form in Water_Parallax.hlsl: 1 = the
    // fresnel split (reflection AND refraction live per view direction),
    // 0 = the legacy lerp(scene, surf, bodyOpacity) rollback. Default 1 —
    // it MUST be uploaded, c11.w == 0 selects the legacy path.
    float qualP[4] = {(float)tier, distFadeK, pierceScale,
                      (float)(g_waterFresnelSplit ? 1 : 0)};
    WaterSetPS(11, qualP, 1, wcFrame, wcKey);

    // c12/c13 = timecycle light (ambient rgb + sky luma, directional rgb + day
    // factor) — the water body/highlights follow it exactly like the other
    // lighting models instead of an unlit hardcoded brightness (night glow fix).
    WaterSetPS(12, lightP, 1, wcFrame, wcKey);
    WaterSetPS(13, directP, 1, wcFrame, wcKey);

    // ---- c14-c18: water feature constants ----
    // c14/c15 = water body contract (VS TEXCOORD5 carries the classified
    // codes). OFF (or no data): c14/c15 all-zero -> the PS's mag gate pins
    // every body scale to exactly 1.0 (pre-contract algebra). c14.y = 2e-4
    // is a hair above the PS's 1e-4 "unset" threshold: the contract forces
    // w=1 (full deviations) when both dv.y and p0.y read as unset, so a
    // blend that ramped to 0 at a type-change edge must read as "ramped to
    // default", not "unset".
    float bodyContract[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float bodyContractOn[4] = {0.0f, 2e-4f, 0.0f, 0.0f};
    WaterSetPS(14, bodyOn ? bodyContractOn : bodyContract, 1, wcFrame, wcKey);
    WaterSetPS(15, bodyContract, 1, wcFrame, wcKey);

    // c16 = (foamTexValid, foamTexWeight, softIsecGain, reflMix)
    // The first three are the M2/M3/M6 slots (foam texture blend / soft
    // intersection / isec foam mask) which this lane does not port: 0 is
    // their documented pre-feature identity. .w = waterReflectionMix
    // (INI key, default 0.7) — global reflection lobe weight, read by every
    // style through WaterReflMix. NaN -> 0.7 default, band [0,1].
    float reflMix = config ? config->waterReflectionMix : 0.7f;
    if(!(reflMix == reflMix)) reflMix = 0.7f;
    if(reflMix < 0.0f) reflMix = 0.0f;
    if(reflMix > 1.0f) reflMix = 1.0f;
    float waterFx[4] = {0.0f, 0.0f, 0.0f, reflMix};
    WaterSetPS(16, waterFx, 1, wcFrame, wcKey);

    // c17 = (refractValidGain, causticsScale, causticsSpeed, isecFoamGain)
    // refractValidGain: 1 whenever the scene-copy tier is live; the depth
    //   term inside WaterRefractValid self-gates on clipPlanes.z. 0 at tier
    //   0/1 (and when the key is off) -> pre-feature bit-identical.
    // causticsScale: 1 when the caustic texture is live at the RT tier.
    // causticsSpeed: 1 (the Cry PB_time scroll multiplier).
    // isecFoamGain: M6 slot, not ported -> 0.
    RwBool refractOn = config ? config->waterRefractionValid : 1;
    RwBool causOn = waterM5CausticsGate();
    float waterFx2[4] = {(needRT && refractOn) ? 1.0f : 0.0f,
                         (needRT && g_foamTex && causOn) ? 1.0f : 0.0f,
                         causOn ? 1.0f : 0.0f,
                         0.0f};
    WaterSetPS(17, waterFx2, 1, wcFrame, wcKey);

    // The resolved water-style profile is needed by c18.y (reflNormalDamp)
    // and by the c19-c22 pack, so resolve it once here, before its first use.
    WaterProfile eff = WaterProfileForStyleExt(style);
    if(config) eff = ApplyWaterOverrides(eff, config->waterOverrides);

    // c18 = (sssScale, reflNormalDamp, volumeDensity, volumeFresnelBias)
    // sssScale = 2.0 (Cry SubSurfaceScatteringScale); the term is further
    // gated by tier >= 2 + day + above-water in the shader.
    // reflNormalDamp = the resolved profile's reflection-normal lerp toward
    // flat. It lives in the reserved .y slot (NOT in the c19-c22 pack); the
    // shader reads 0 as "unset" (stale pipe binary) and falls back to its
    // documented V default 5/6 (WaterReflDamp).
    // volumeDensity = 1.5 (exp2 fog, opaque within ~1 m), volumeFresnelBias =
    // 0.05 (bias-Schlick F0 for the calm interior reflection). Key off ->
    // .x = 0 makes the SSS term exactly 0 and .z = 0 drives the shader's
    // step(1e-4, z) volume weight to 0 (interior lerps stay identity).
    RwBool sssOn = config ? config->waterSss : 1;
    RwBool volOn = config ? config->waterVolume : 1;
    float waterFx3[4] = {sssOn ? 2.0f : 0.0f, eff.reflNormalDamp,
                         volOn ? 1.5f : 0.0f, volOn ? 0.05f : 0.0f};
    WaterSetPS(18, waterFx3, 1, wcFrame, wcKey);

    // ---- c19-c22: resolved water-style profile (water-modes unification) ----
    // eff = the waterStyle profile merged with the user overrides
    // (WaterOverrides::mask), resolved once per draw above (c18.y reads it
    // too). Only the shader-mapped tunables ship in this step: 16 floats
    // packed in WaterProfile declaration order (waterPipe.h). Style values
    // are today's shader literals (pinned by the static_assert block at the
    // bottom of this file), so the default upload reproduces the pre-profile
    // shader exactly.
    //   c19 = (layer1Scale, layer2Scale, flow1U, flow1V)
    //   c20 = (flow2U, flow2V, layer1Amp, layer2Amp)
    //   c21 = (layerBlend, fineScale, fineWeight, crossWeight)
    //   c22 = (cellMaskPower, waveMix, foamGain, foamThresh)
    // The remaining tunables (fresnel curves, foam depth mask, spec distance
    // row, legacy opacity, exp-refraction, distFadeFloor) are resolved here
    // too but stay inline in the shader until a later step maps them.
    float profileP0[4] = {eff.layer1Scale, eff.layer2Scale, eff.flow1U, eff.flow1V};
    float profileP1[4] = {eff.flow2U, eff.flow2V, eff.layer1Amp, eff.layer2Amp};
    float profileP2[4] = {eff.layerBlend, eff.fineScale, eff.fineWeight, eff.crossWeight};
    float profileP3[4] = {eff.cellMaskPower, eff.waveMix, eff.foamGain, eff.foamThresh};
    WaterSetPS(19, profileP0, 1, wcFrame, wcKey);
    WaterSetPS(20, profileP1, 1, wcFrame, wcKey);
    WaterSetPS(21, profileP2, 1, wcFrame, wcKey);
    WaterSetPS(22, profileP3, 1, wcFrame, wcKey);

    // ---- Textures + sampler states ----
    // s0 = scene colour copy (refraction), s1 = mip-mapped detail normals,
    // s2 = raw scene depth copy, s4 = caustic/foam tile. Raw SetTexture
    // bypasses RW's state cache — clear the cached stage-0 raster first
    // (RenderLumaPass idiom). Tier 0/1 never fetch s0/s2 (no copies exist),
    // and s4 is only fetched at tier >= 2 with caustics live, so only bind +
    // configure the stages this draw's shader can actually read (stages mask
    // from waterPipe_setRenderState; stage 1 is always live).
    if(stages & (1u << 0)){
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
        g_d3dDevice->SetTexture(0, needRT ? g_sceneTexture : nullptr);
    }
    g_d3dDevice->SetTexture(1, g_detailTex);
    if(stages & (1u << 2)){
        extern IDirect3DTexture9 *g_waterDepthSampleTex;
        IDirect3DTexture9 *depthTex = g_waterDepthSampleTex ? g_waterDepthSampleTex : g_depthTexture;
        g_d3dDevice->SetTexture(2, (needRT && depthValid) ? depthTex : nullptr);
    }
    if(stages & (1u << 4))
        g_d3dDevice->SetTexture(4, g_foamTex);

    if(stages & (1u << 0)){
        g_d3dDevice->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        g_d3dDevice->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        g_d3dDevice->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        g_d3dDevice->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        g_d3dDevice->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    }

    g_d3dDevice->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    g_d3dDevice->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    // Mip-correct LOD: trilinear on the detail texture (req 3).
    g_d3dDevice->SetSamplerState(1, D3DSAMP_MIPFILTER,
        g_detailTexHasMips ? D3DTEXF_LINEAR : D3DTEXF_NONE);
    g_d3dDevice->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    g_d3dDevice->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);

    if(stages & (1u << 2)){
        // PARTIAL (quarter-res prepass) depth wants bilinear: point-sampling
        // the upscaled alias is what turned coverage edges and far-clear
        // pixels into dithered speckle. Full-res INTZ copy keeps POINT (exact
        // per-pixel depth).
        bool partial = (g_waterDepthSrc == 2);
        g_d3dDevice->SetSamplerState(2, D3DSAMP_MINFILTER,
            partial ? D3DTEXF_LINEAR : D3DTEXF_POINT);
        g_d3dDevice->SetSamplerState(2, D3DSAMP_MAGFILTER,
            partial ? D3DTEXF_LINEAR : D3DTEXF_POINT);
        g_d3dDevice->SetSamplerState(2, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        g_d3dDevice->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        g_d3dDevice->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    }

    // s4 = caustic/foam tile: wrapping (world-anchored scrolling UVs) and
    // trilinear when the hardware mip chain exists.
    if(stages & (1u << 4)){
        g_d3dDevice->SetSamplerState(4, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        g_d3dDevice->SetSamplerState(4, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        g_d3dDevice->SetSamplerState(4, D3DSAMP_MIPFILTER,
            g_foamTexHasMips ? D3DTEXF_LINEAR : D3DTEXF_NONE);
        g_d3dDevice->SetSamplerState(4, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        g_d3dDevice->SetSamplerState(4, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    }

    // The alpha/blend/fog/depth block is snapshotted by the caller before the
    // draw (CaptureWaterDrawState) and put back by RestoreWaterDrawState.
    // Tier >= 2: opaque replace — translucency is composited in-shader (lerp
    // with the refracted scene), so no alpha blending is wanted at the draw.
    // Tier 0/1: no scene copy exists — the shader returns an opacity alpha
    // and the classic SRCALPHA/INVSRCALPHA blend (SA/re3 water convention)
    // composites it live against the framebuffer for free.
    if(tier >= 2){
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)false);
    }else{
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)true);
    }
    // Double-sided single pass: the sheet must render from BELOW as well
    // (underwater view of the surface). A backface-culled draw split the
    // plane into front/back halves and showed as seams along the surface
    // edges from under the water. The frame's own cull mode is snapshotted by
    // the caller and restored by RestoreWaterDrawState.
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLNONE);

    // FOGENABLE: the water draw runs fog-off (the shader carries its own
    // horizon/haze grade). THREE LAYERS, not the old L1-only
    // RwRenderStateSet: an L1-only write no-ops whenever the rw cache already
    // holds the value while the DEVICE has drifted (the pipeStateSet
    // doctrine — see pipeline_state.cpp pipeDeviceStateSet). That desync is
    // exactly what the [WaterDraw] ... fog=1 receipt exposed: the draw
    // intended fog-off but the device kept the game's fog ON, so the sheet
    // was D3D-fogged like the rest of the scene (dense underwater fog ->
    // submerged water went black with the scene).
    pipeDeviceStateSet(D3DRS_FOGENABLE, FALSE);

    // Depth: test against the scene (the depth copy re-bound the live INTZ
    // DS) but never write. At the opaque tier the water sheet covers the
    // screen, and a depth write would poison INTZ for every later pass.
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)true);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)false);

    // Lane G2: the water sheet is the other big camera-centred plane. Log
    // RT0/viewport/Z once per throttle window so a non-screen target or a
    // Z-state leak at the draw is visible in the log.
    SkyRTProbe("water.draw");
    WaterConstLog();
}
