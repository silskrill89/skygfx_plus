// water_resources.cpp - D3D resources: scene/depth copies, detail/foam
// textures, device sync, RT lifecycle, shutdown (split from waterPipe.cpp).
#include "water_shared.h"

IDirect3DTexture9 *g_sceneTexture = nullptr;
static int g_sceneWidth = 0, g_sceneHeight = 0;

// Scene depth copy (raw window-space z, R32F) for shore blending.
IDirect3DTexture9 *g_depthTexture = nullptr;
int g_depthWidth = 0, g_depthHeight = 0;

// Depth-copy cadence key (PERF8): the water draw never writes depth
// (ZWRITEENABLE is forced off in WaterSetDrawState), so a second water flush
// in the SAME render frame against the same screen RT, depth-stencil surface
// and viewport would copy byte-identical depth. The key is only ever
// COMPARED, never dereferenced, and is cleared whenever the frame or any part
// of the target changes (and on device loss / RT release), so a stale surface
// pointer can never be trusted across frames.
RwUInt32 s_depthCopyFrame = 0xFFFFFFFF;
int s_depthCopyW = 0, s_depthCopyH = 0;
IDirect3DSurface9 *s_depthCopyRT = nullptr;
IDirect3DSurface9 *s_depthCopyDS = nullptr;
IDirect3DTexture9 *s_depthCopyTex = nullptr;

void InvalidateDepthCopy(void)
{
    s_depthCopyFrame = 0xFFFFFFFF;
    s_depthCopyW = s_depthCopyH = 0;
    s_depthCopyRT = s_depthCopyDS = nullptr;
    s_depthCopyTex = nullptr;
}

// Scene colour copy cadence key (PA5): the backbuffer->scene StretchRect ran on
// EVERY water flush at tier >= 2, so a frame with N water flushes paid N
// fullscreen copies into the same texture. One capture per render frame is
// enough for the refraction source: consecutive flushes share the screen RT,
// depth-stencil surface, viewport and scene texture, and the first capture of
// the frame is the scene the water is meant to refract. Same doctrine as the
// depth key above: the pointers are only ever COMPARED, never dereferenced,
// and the key is cleared whenever the frame, target, viewport or scene texture
// changes (and on device loss / RT release), so a stale surface pointer is
// never trusted across frames.
static RwUInt32 s_sceneCopyFrame = 0xFFFFFFFF;
static int s_sceneCopyW = 0, s_sceneCopyH = 0;
static IDirect3DSurface9 *s_sceneCopyRT = nullptr;
static IDirect3DSurface9 *s_sceneCopyDS = nullptr;
static IDirect3DTexture9 *s_sceneCopyTex = nullptr;

static void InvalidateSceneCopy(void)
{
    s_sceneCopyFrame = 0xFFFFFFFF;
    s_sceneCopyW = s_sceneCopyH = 0;
    s_sceneCopyRT = s_sceneCopyDS = nullptr;
    s_sceneCopyTex = nullptr;
}

// Detail normal map (RGB = tangent-space normal, A = height). A real texture
// with a hardware mip chain — the old procedural hash noise had no mips,
// which is exactly what aliased into the sub-pixel sparkle at distance.
IDirect3DTexture9 *g_detailTex = nullptr;
bool g_detailTexHasMips = false;
// Draws left before a FAILED detail bake may be re-attempted (mirrors the
// foam bake's FOAM_BAKE_RETRY_DRAWS): without it a LockRect failure rebuilt
// the full 256x256 heightfield + normal fill on EVERY water flush.
static int s_detailRetryDraws = 0;
#define DETAIL_BAKE_RETRY_DRAWS 120

// Caustic/foam texture (s4). Procedural tile generated on the CPU next to the
// detail map: .r = RAGE foam mask, .g = ridged "caustic web", .b = a second
// ridged scale for breakup. The M5 caustics consumer (Water_Parallax.hlsl
// WaterCaustics) reads .gb; the .r mask is the same RAGE foam field the
// foam-texture consumers use. MANAGED pool + hardware mip chain.
IDirect3DTexture9 *g_foamTex = nullptr;
bool g_foamTexHasMips = false;
// Caustics gate the .gb channels were last baked with (-1 = never). Lets
// EnsureFoamTex re-bake when the key flips (INI edit or menu toggle).
static int s_foamCausGate = -1;
// Draws left before a FAILED foam/caustics bake may be re-attempted. The
// successful bake is cached forever (s_foamCausGate), so this only matters on
// the failure path (texture create / LockRect): without it a failed bake
// re-ran the full 256x256 CPU bake on EVERY water draw.
static int s_foamRetryDraws = 0;
#define FOAM_BAKE_RETRY_DRAWS 120

void waterPipe_shutdown(void)
{
    g_waterParallaxActive = false;
    // Never touch the device from shutdown (it may already be torn down) --
    // just drop any pending snapshot.
    s_pendingWaterValid = false;
    // DLL_PROCESS_DETACH only (main.cpp): this IS the teardown path, and by
    // the time it runs the game has already destroyed its D3D9 device. A COM
    // Release on a device-owned texture then stores the refcount into memory
    // the device teardown already freed (the write-after-free ShutdownEnvMap
    // documents for the env-map rasters). Poison-guard only: null every
    // cached pointer, never Release -- process exit reclaims the objects.
    // The live-device path is waterPipe_ReleaseDefaultPoolResources (postfx
    // OnDeviceReset), which still Releases.
    if(dbglog_first("water_detach_skip"))
        dbglog("[water] DLL detach: device gone, skipping texture releases");
    g_sceneTexture = nullptr;
    g_sceneWidth = g_sceneHeight = 0;
    g_depthTexture = nullptr;
    g_depthWidth = g_depthHeight = 0;
    InvalidateDepthCopy();
    InvalidateSceneCopy();
    g_detailTex = nullptr;
    g_detailTexHasMips = false;
    s_detailRetryDraws = 0;
    g_foamTex = nullptr;
    g_foamTexHasMips = false;
    s_foamCausGate = -1;
    s_foamRetryDraws = 0;
    InvalidateWaterConstCache();
}

// Release the D3DPOOL_DEFAULT water RTs (scene colour + depth copies) before
// the device is Reset. Called from postfx's ReleaseDefaultPoolResources (the
// OnDeviceReset path) so a Reset can never fail on a live water RT; both
// textures are recreated lazily by EnsureSceneTexture/EnsureDepthTexture on
// the next draw. The MANAGED detail texture is not DEFAULT pool and is left
// alone (it survives Reset on the same device).
void waterPipe_ReleaseDefaultPoolResources(void)
{
    if(g_sceneTexture){ g_sceneTexture->Release(); g_sceneTexture = nullptr; }
    g_sceneWidth = g_sceneHeight = 0;
    if(g_depthTexture){ g_depthTexture->Release(); g_depthTexture = nullptr; }
    g_depthWidth = g_depthHeight = 0;
    InvalidateDepthCopy();
    InvalidateSceneCopy();
    // Device Reset wipes all shader constants: the byte cache is only ever
    // keyed on renderFrame, so drop it here too (same rule as the device-swap
    // path in SyncDevice).
    InvalidateWaterConstCache();
}

// Re-acquire the D3D9 device and drop stale D3DPOOL_DEFAULT refraction RTs.
// Water-local device-loss handling (postfx OnDeviceReset/ReleaseDefaultPoolResources
// is a separate lane) — recreate lazily when the device is lost or replaced.
void SyncDevice(void)
{
    IDirect3DDevice9 *dev = *(IDirect3DDevice9**)0xC97C28;
    if(!dev) return;
    if(dev != g_d3dDevice){
        // Device was recreated — the old DEFAULT-pool textures died with the
        // old device; do NOT Release() the dangling pointers, just forget them.
        g_sceneTexture = nullptr;
        g_sceneWidth = g_sceneHeight = 0;
        g_depthTexture = nullptr;
        g_depthWidth = g_depthHeight = 0;
        InvalidateDepthCopy();
        InvalidateSceneCopy();
        // MANAGED detail/foam textures belonged to the OLD device object.
        // Never Release() them: the old device is gone and its resources were
        // freed with it (same UAF rule as waterPipe_shutdown). Dropping the
        // pointers is safe; they are recreated lazily on the new device.
        if(g_detailTex || g_foamTex)
            dbglog("[WaterRes] device swap %p -> %p: dropped detail=%d foam=%d (no release)",
                   (void*)g_d3dDevice, (void*)dev, g_detailTex ? 1 : 0, g_foamTex ? 1 : 0);
        g_detailTex = nullptr;
        g_detailTexHasMips = false;
        s_detailRetryDraws = 0;
        g_foamTex = nullptr;
        g_foamTexHasMips = false;
        s_foamCausGate = -1;
        s_foamRetryDraws = 0;
        InvalidateWaterConstCache();   // new device: cached constant bytes are gone
        g_d3dDevice = dev;
        return;
    }
    // Device lost (alt-tab / mode switch before Reset): drop our RTs now so the
    // game's upcoming Reset() can succeed, and skip custom water this frame.
    // Test either RT: EnsureSceneTexture can fail on an out-of-memory frame and
    // leave g_sceneTexture NULL while the DEFAULT-pool depth RT from an earlier
    // frame is still alive and would block the game's Reset().
    if((g_sceneTexture || g_depthTexture) && g_d3dDevice->TestCooperativeLevel() != D3D_OK){
        if(g_sceneTexture){ g_sceneTexture->Release(); g_sceneTexture = nullptr; }
        g_sceneWidth = g_sceneHeight = 0;
        if(g_depthTexture){ g_depthTexture->Release(); g_depthTexture = nullptr; }
        g_depthWidth = g_depthHeight = 0;
        InvalidateDepthCopy();
        InvalidateSceneCopy();
        if(dbglog_throttle("water_lost"))
            dbglog("[water] device lost, released refraction/depth RTs");
    }
}

void EnsureSceneTexture(int w, int h)
{
    if(!g_d3dDevice) return;
    if(g_sceneTexture && g_sceneWidth == w && g_sceneHeight == h) return;
    if(g_sceneTexture){ g_sceneTexture->Release(); g_sceneTexture = nullptr; }
    g_sceneWidth = g_sceneHeight = 0;
    // The scene copy key names the old texture: drop it before CreateTexture
    // can hand back a recycled pointer for a different surface.
    InvalidateSceneCopy();
    if(w < 1 || h < 1) return;
    // Match the bound RT's format instead of assuming X8R8G8B8: StretchRect
    // needs a compatible source/destination pair, and windowed or
    // A8R8G8B8-backed modes would fail the copy (silently, before the HRESULT
    // check). Falls back to the old hardcoded format if the query fails.
    D3DFORMAT fmt = D3DFMT_X8R8G8B8;
    IDirect3DSurface9 *rt0 = nullptr;
    if(SUCCEEDED(g_d3dDevice->GetRenderTarget(0, &rt0)) && rt0){
        D3DSURFACE_DESC desc;
        if(SUCCEEDED(rt0->GetDesc(&desc))) fmt = desc.Format;
    }
    if(rt0) rt0->Release();
    HRESULT hr = g_d3dDevice->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET,
        fmt, D3DPOOL_DEFAULT, &g_sceneTexture, nullptr);
    if(FAILED(hr)){
        // Defensive: never leak an out pointer written on a failed create.
        if(g_sceneTexture) g_sceneTexture->Release();
        g_sceneTexture = nullptr;
        return;
    }
    if(!g_sceneTexture) return;
    g_sceneWidth = w; g_sceneHeight = h;
}

// R32F depth-copy RT (raw window-space z copied from the INTZ depth-stencil).
void EnsureDepthTexture(int w, int h)
{
    if(!g_d3dDevice) return;
    if(g_depthTexture && g_depthWidth == w && g_depthHeight == h) return;
    if(g_depthTexture){ g_depthTexture->Release(); g_depthTexture = nullptr; }
    g_depthWidth = g_depthHeight = 0;
    // The depth copy key names the old texture: drop it before CreateTexture
    // can hand back a recycled pointer for a different surface (same rule as
    // InvalidateSceneCopy in EnsureSceneTexture).
    InvalidateDepthCopy();
    if(w < 1 || h < 1) return;
    HRESULT hr = g_d3dDevice->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET,
        D3DFMT_R32F, D3DPOOL_DEFAULT, &g_depthTexture, nullptr);
    if(FAILED(hr) || !g_depthTexture){
        if(g_depthTexture){ g_depthTexture->Release(); g_depthTexture = nullptr; }
        if(dbglog_throttle("water_nodepthrt"))
            dbglog("[water] R32F depth RT unavailable (%dx%d hr=0x%08X)", w, h, hr);
        return;
    }
    g_depthWidth = w; g_depthHeight = h;
}

void CopySceneToTexture(const D3DVIEWPORT9 &vp)
{
    if(!g_d3dDevice || !g_sceneTexture) return;
    IDirect3DSurface9 *backBuf = nullptr, *ds = nullptr;
    g_d3dDevice->GetRenderTarget(0, &backBuf);
    g_d3dDevice->GetDepthStencilSurface(&ds);
    // Per-frame cadence (PA5): keyed exactly like the depth copy below --
    // render frame + RT + viewport + DS -- plus the scene texture it fills.
    // Only a SUCCESSFUL copy arms the key; a changed key re-copies.
    RwUInt32 frame = RWSRCGLOBAL(renderFrame);
    bool sameCopy = backBuf != nullptr && frame == s_sceneCopyFrame &&
                    vp.Width == s_sceneCopyW && vp.Height == s_sceneCopyH &&
                    backBuf == s_sceneCopyRT && ds == s_sceneCopyDS &&
                    g_sceneTexture == s_sceneCopyTex;
    if(!sameCopy){
        IDirect3DSurface9 *sceneSurf = nullptr;
        g_sceneTexture->GetSurfaceLevel(0, &sceneSurf);
        if(backBuf && sceneSurf){
            // A failed copy leaves last frame's contents in the RT; the shader
            // would then refract a stale image. Log once, keep going (the draw
            // itself is still valid).
            HRESULT hr = g_d3dDevice->StretchRect(backBuf, nullptr, sceneSurf, nullptr, D3DTEXF_POINT);
            if(FAILED(hr)){
                if(dbglog_throttle("water_scenecopy"))
                    dbglog("[water] scene copy StretchRect failed hr=0x%08X", hr);
                InvalidateSceneCopy();
            }else{
                s_sceneCopyFrame = frame;
                s_sceneCopyW = vp.Width; s_sceneCopyH = vp.Height;
                s_sceneCopyRT = backBuf; s_sceneCopyDS = ds;
                s_sceneCopyTex = g_sceneTexture;
            }
        }else{
            InvalidateSceneCopy();
        }
        if(sceneSurf) sceneSurf->Release();
    }
    if(backBuf) backBuf->Release();
    if(ds) ds->Release();
}

// True when the current viewport AND the bound RT0 are the real screen-sized
// target. The scene/depth copies are only meaningful for the main screen
// pass: a flush under a reflection / sub-render viewport would capture that
// small off-screen surface and then key the RT pool to its dims. Compares
// against the trusted screen-size cache (GetScreenSize), falling back to
// viewport-vs-RT when no trusted size has been captured yet.
bool ScreenSizedTarget(const D3DVIEWPORT9 &vp)
{
    if(!g_d3dDevice) return false;
    int screenW = 0, screenH = 0;
    bool trusted = GetScreenSize(&screenW, &screenH);
    if(trusted && ((int)vp.Width != screenW || (int)vp.Height != screenH))
        return false;
    IDirect3DSurface9 *rt0 = nullptr;
    if(SUCCEEDED(g_d3dDevice->GetRenderTarget(0, &rt0)) && rt0){
        D3DSURFACE_DESC desc;
        bool ok = true;
        if(SUCCEEDED(rt0->GetDesc(&desc))){
            if((int)desc.Width != (int)vp.Width || (int)desc.Height != (int)vp.Height) ok = false;
            if(trusted && ((int)desc.Width != screenW || (int)desc.Height != screenH)) ok = false;
        }
        rt0->Release();
        if(!ok) return false;
    }else if(rt0){
        rt0->Release();
    }
    return true;
}

// ============================================================
// Detail normal map generation (CPU, tileable; GPU builds the mip chain).
// Periodic value noise + two seam-free directional ripple trains -> looks
// like capillary wave detail; central-difference normals with wraparound.
// ============================================================
static inline float DetailHash(int x, int y)
{
    unsigned int n = (unsigned int)(x * 374761393 + y * 668265263);
    n = (n ^ (n >> 13)) * 1274126177u;
    n ^= n >> 16;
    return (float)(n & 0xFFFFFF) / 16777215.0f;
}

// Periodic value noise: lattice wraps at `period` cells so the tile is seamless.
static float DetailValueNoise(float x, float y, int period)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    int x0 = ((xi % period) + period) % period;
    int y0 = ((yi % period) + period) % period;
    int x1 = (x0 + 1) % period, y1 = (y0 + 1) % period;
    float sx = fx * fx * (3.0f - 2.0f * fx);
    float sy = fy * fy * (3.0f - 2.0f * fy);
    float a = DetailHash(x0, y0), b = DetailHash(x1, y0);
    float c = DetailHash(x0, y1), d = DetailHash(x1, y1);
    return a + (b - a) * sx + (c - a) * sy + (a - b - c + d) * sx * sy;
}

#define DETAIL_TEX_N 256

void EnsureDetailNormalTex(void)
{
    if(g_detailTex) return;
    if(!g_d3dDevice) return;
    // Failure backoff: a failed bake waits DETAIL_BAKE_RETRY_DRAWS draws
    // instead of re-running the 256x256 generation on every flush.
    if(s_detailRetryDraws > 0){ s_detailRetryDraws--; return; }

    // AUTOGENMIPMAP gives a real hardware mip chain (req: mip-correct LOD).
    HRESULT hr = g_d3dDevice->CreateTexture(DETAIL_TEX_N, DETAIL_TEX_N, 0,
        D3DUSAGE_AUTOGENMIPMAP, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
        &g_detailTex, nullptr);
    if(FAILED(hr) && g_detailTex){ g_detailTex->Release(); g_detailTex = nullptr; }
    g_detailTexHasMips = SUCCEEDED(hr) && g_detailTex != nullptr;
    if(!g_detailTex){
        // Fallback: single-level texture (MIPFILTER off at bind time).
        hr = g_d3dDevice->CreateTexture(DETAIL_TEX_N, DETAIL_TEX_N, 1,
            0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_detailTex, nullptr);
        g_detailTexHasMips = false;
        if(FAILED(hr) || !g_detailTex){
            if(g_detailTex){ g_detailTex->Release(); g_detailTex = nullptr; }
            s_detailRetryDraws = DETAIL_BAKE_RETRY_DRAWS;
            if(dbglog_throttle("water_nodetail"))
                dbglog("[water] detail normal texture create failed hr=0x%08X", hr);
            return;
        }
    }

    // ---- tileable heightfield ----
    static float s_h[DETAIL_TEX_N * DETAIL_TEX_N];
    const float hNorm = 1.0f / (0.500f + 0.250f + 0.125f + 0.16f + 0.10f);
    for(int y = 0; y < DETAIL_TEX_N; y++){
        for(int x = 0; x < DETAIL_TEX_N; x++){
            float u = (float)x / (float)DETAIL_TEX_N;
            float v = (float)y / (float)DETAIL_TEX_N;
            float h = 0.0f;
            h += 0.500f * DetailValueNoise(u *  8.0f, v *  8.0f,  8);
            h += 0.250f * DetailValueNoise(u * 16.0f, v * 16.0f, 16);
            h += 0.125f * DetailValueNoise(u * 32.0f, v * 32.0f, 32);
            // Directional ripple trains; integer frequencies over the tile
            // keep them seamless (phase noise is periodic too).
            float ph1 = 6.2831853f * DetailValueNoise(u * 4.0f, v * 4.0f, 4);
            float ph2 = 6.2831853f * DetailValueNoise(u * 6.0f, v * 6.0f, 6);
            h += 0.16f * (0.5f + 0.5f * sinf(6.2831853f * ( 3.0f * u + 1.0f * v) + ph1));
            h += 0.10f * (0.5f + 0.5f * sinf(6.2831853f * (-2.0f * u + 3.0f * v) + ph2));
            s_h[y * DETAIL_TEX_N + x] = h * hNorm;
        }
    }

    D3DLOCKED_RECT lr;
    if(FAILED(g_detailTex->LockRect(0, &lr, nullptr, 0))){
        g_detailTex->Release();
        g_detailTex = nullptr;
        g_detailTexHasMips = false;
        s_detailRetryDraws = DETAIL_BAKE_RETRY_DRAWS;
        return;
    }
    for(int y = 0; y < DETAIL_TEX_N; y++){
        DWORD *dst = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch);
        int ym = (y + DETAIL_TEX_N - 1) & (DETAIL_TEX_N - 1);
        int yp = (y + 1) & (DETAIL_TEX_N - 1);
        for(int x = 0; x < DETAIL_TEX_N; x++){
            int xm = (x + DETAIL_TEX_N - 1) & (DETAIL_TEX_N - 1);
            int xp = (x + 1) & (DETAIL_TEX_N - 1);
            float hC = s_h[y * DETAIL_TEX_N + x];
            float nx = (s_h[y  * DETAIL_TEX_N + xm] - s_h[y  * DETAIL_TEX_N + xp]) * 3.0f;
            float ny = (s_h[ym * DETAIL_TEX_N + x ] - s_h[yp * DETAIL_TEX_N + x ]) * 3.0f;
            float nz = 1.0f;
            float invLen = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz);
            nx *= invLen; ny *= invLen; nz *= invLen;
            int r = (int)((nx * 0.5f + 0.5f) * 255.0f + 0.5f);
            int g = (int)((ny * 0.5f + 0.5f) * 255.0f + 0.5f);
            int b = (int)((nz * 0.5f + 0.5f) * 255.0f + 0.5f);
            int a = (int)(hC * 255.0f + 0.5f);
            if(r < 0) r = 0; if(r > 255) r = 255;
            if(g < 0) g = 0; if(g > 255) g = 255;
            if(b < 0) b = 0; if(b > 255) b = 255;
            if(a < 0) a = 0; if(a > 255) a = 255;
            dst[x] = ((DWORD)a << 24) | ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
        }
    }
    g_detailTex->UnlockRect(0);
    if(g_detailTexHasMips)
        g_detailTex->GenerateMipSubLevels();
    s_detailRetryDraws = 0;
    dbglog("[water] detail normal tex %dx%d mips=%d", DETAIL_TEX_N, DETAIL_TEX_N,
           g_detailTexHasMips ? 1 : 0);
}

// ============================================================
// Caustic/foam tile generation (CPU, tileable; GPU builds the mip chain).
// Periodic jittered-grid cellular bubble rims (toroidal F1 distance ->
// seamless tiling) + per-pixel white noise + a large-scale periodic coverage
// mask, then the M5 caustic channels: .g = a ridged value-noise "web"
// (folded Perlin -> thin bright ridges that read as caustic filaments after
// WaterCaustics' Cry sharpen), .b = a second higher-frequency scale for
// breakup. Read by Water_Parallax.hlsl at s4 (.gb caustics; .r is the RAGE
// foam mask field).
// ============================================================
static inline float FoamHash2(int x, int y, int salt)
{
    return DetailHash(x * 2 + salt, y * 3 + salt * 7 + 1);
}

#define FOAM_TEX_N 256
#define FOAM_CELLS 8

void EnsureFoamTex(void)
{
    RwBool causOn = waterM5CausticsGate();
    // Bake matches the live gate -> done. Gate flipped since the bake ->
    // fall through and rewrite the channels (managed pool re-lock; the .r
    // foam mask is regenerated identically, only .gb are gate-zeroed).
    if(g_foamTex && s_foamCausGate == (int)causOn) return;
    if(!g_d3dDevice) return;
    // Bake cadence: a failure backs off for FOAM_BAKE_RETRY_DRAWS draws instead
    // of re-baking per water draw (the tile is cosmetic; a late retry is free).
    if(s_foamRetryDraws > 0){ s_foamRetryDraws--; return; }

    if(!g_foamTex){
        // AUTOGENMIPMAP: the caustic fetch rides scrolling UVs — mips keep it
        // alias-free at distance (same req as the detail map).
        HRESULT hr = g_d3dDevice->CreateTexture(FOAM_TEX_N, FOAM_TEX_N, 0,
            D3DUSAGE_AUTOGENMIPMAP, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
            &g_foamTex, nullptr);
        if(FAILED(hr) && g_foamTex){ g_foamTex->Release(); g_foamTex = nullptr; }
        g_foamTexHasMips = SUCCEEDED(hr) && g_foamTex != nullptr;
        if(!g_foamTex){
            // Fallback: single-level texture (MIPFILTER off at bind time).
            hr = g_d3dDevice->CreateTexture(FOAM_TEX_N, FOAM_TEX_N, 1,
                0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_foamTex, nullptr);
            g_foamTexHasMips = false;
            if(FAILED(hr) || !g_foamTex){
                if(g_foamTex){ g_foamTex->Release(); g_foamTex = nullptr; }
                s_foamRetryDraws = FOAM_BAKE_RETRY_DRAWS;
                if(dbglog_throttle("water_nofoam"))
                    dbglog("[water] foam texture create failed hr=0x%08X", hr);
                return;
            }
        }
    }

    // Periodic jittered feature-point grid (FOAM_CELLS^2 cells, one point
    // each, jitter inside the cell -> organic, never a regular dot lattice).
    static float s_px[FOAM_CELLS * FOAM_CELLS];
    static float s_py[FOAM_CELLS * FOAM_CELLS];
    const float cell = (float)FOAM_TEX_N / (float)FOAM_CELLS;
    for(int j = 0; j < FOAM_CELLS; j++){
        for(int i = 0; i < FOAM_CELLS; i++){
            s_px[j * FOAM_CELLS + i] = ((float)i + FoamHash2(i, j, 1)) * cell;
            s_py[j * FOAM_CELLS + i] = ((float)j + FoamHash2(i, j, 2)) * cell;
        }
    }

    D3DLOCKED_RECT lr;
    if(FAILED(g_foamTex->LockRect(0, &lr, nullptr, 0))){
        g_foamTex->Release();
        g_foamTex = nullptr;
        g_foamTexHasMips = false;   // flag follows the pointer (recreate path recomputes it)
        s_foamRetryDraws = FOAM_BAKE_RETRY_DRAWS;
        return;
    }
    const float blobR = cell * 0.55f;              // bubble rim radius (px)
    const float invBlobR = 1.0f / (blobR > 1e-3f ? blobR : 1e-3f);
    const int cellI = FOAM_TEX_N / FOAM_CELLS;
    for(int y = 0; y < FOAM_TEX_N; y++){
        DWORD *dst = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch);
        float v = (float)y / (float)FOAM_TEX_N;
        for(int x = 0; x < FOAM_TEX_N; x++){
            // F1 distance to the nearest feature point, toroidal: 3x3 wrapped
            // cell neighbourhood + delta fold into [-N/2, N/2] -> seamless.
            int cx = x / cellI;
            int cy = y / cellI;
            float d1 = 1e9f;
            for(int oy = -1; oy <= 1; oy++){
                for(int ox = -1; ox <= 1; ox++){
                    int ix = (cx + ox + FOAM_CELLS) % FOAM_CELLS;
                    int iy = (cy + oy + FOAM_CELLS) % FOAM_CELLS;
                    float dx = (float)x - s_px[iy * FOAM_CELLS + ix];
                    float dy = (float)y - s_py[iy * FOAM_CELLS + ix];
                    if(dx >  (float)FOAM_TEX_N * 0.5f) dx -= (float)FOAM_TEX_N;
                    if(dx < -(float)FOAM_TEX_N * 0.5f) dx += (float)FOAM_TEX_N;
                    if(dy >  (float)FOAM_TEX_N * 0.5f) dy -= (float)FOAM_TEX_N;
                    if(dy < -(float)FOAM_TEX_N * 0.5f) dy += (float)FOAM_TEX_N;
                    float d = sqrtf(dx * dx + dy * dy);
                    if(d < d1) d1 = d;
                }
            }
            float blob = 1.0f - d1 * invBlobR;     // 1 at the point -> 0 at blobR
            if(blob < 0.0f) blob = 0.0f;
            blob = blob * blob * (3.0f - 2.0f * blob);   // smoothstep the rim
            // Per-pixel white noise breaks the cellular regularity; the
            // large-scale periodic mask varies the coverage across the tile.
            float noise = DetailHash(x, y);
            float u = (float)x / (float)FOAM_TEX_N;
            float mask = 0.55f + 0.45f * DetailValueNoise(u * 4.0f, v * 4.0f, 4);
            float f = (blob * 0.8f + noise * 0.30f) * mask;
            if(f > 1.0f) f = 1.0f;
            if(f < 0.0f) f = 0.0f;
            // M5 caustic channels (DISTINCT from the foam mask .r) so
            // WaterCaustics sharpens caustics, not foam: periodic value noise
            // keeps the tile seamless, same recipe family as the detail map.
            float ridge = DetailValueNoise(u * 6.0f, v * 6.0f, 6);
            float web   = 1.0f - fabsf(ridge * 2.0f - 1.0f);   // fold -> [0,1] ridges
            web = web * web * (3.0f - 2.0f * web);             // sharpen the ridge
            float web2  = DetailValueNoise(u * 14.0f, v * 14.0f, 14);
            int cr = (int)(f * 255.0f + 0.5f);
            // The caustics key gates the caustic channels AT THE SOURCE —
            // OFF bakes .g/.b to 0 (pre-feature texture), ON keeps the exact
            // shipped rounding. The .r foam mask is untouched.
            int cg = causOn ? (int)(web * 255.0f + 0.5f) : 0;
            int cb = causOn ? (int)(web2 * 255.0f + 0.5f) : 0;
            if(cr < 0) cr = 0; if(cr > 255) cr = 255;
            if(cg < 0) cg = 0; if(cg > 255) cg = 255;
            if(cb < 0) cb = 0; if(cb > 255) cb = 255;
            dst[x] = ((DWORD)255 << 24) | ((DWORD)cr << 16) | ((DWORD)cg << 8) | (DWORD)cb;
        }
    }
    g_foamTex->UnlockRect(0);
    if(g_foamTexHasMips)
        g_foamTex->GenerateMipSubLevels();
    dbglog("[water] foam tex %dx%d mips=%d caustics=%d", FOAM_TEX_N, FOAM_TEX_N,
           g_foamTexHasMips ? 1 : 0, (int)causOn);
    s_foamCausGate = (int)causOn;   // bake recorded: matches the live gate now
    s_foamRetryDraws = 0;
}
