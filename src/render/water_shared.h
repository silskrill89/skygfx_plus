// water_shared.h - cross-TU contract for the waterPipe.cpp split.

#include "skygfx.h"
#include "render/postfx.h"
#include "waterPipe.h"
#include <d3d9.h>
#include <math.h>
#include <string.h>

extern void *Water_Parallax;
extern void *Water_IV;
extern void *Water_V;
extern void *Water_VS;

// ---- Water style ids (INI SkyGfx/waterStyle) ----
// 0 = Xbox core, 1 = GTA IV, 2 = GTA V recipe, 3 = dedicated GTA5 RAGE port
// (Water_Parallax.hlsl main_gta5). Mirrors the waterStyleMap in main.cpp.
enum WaterStyleId {
	WATER_STYLE_XBOX = 0,
	WATER_STYLE_IV   = 1,
	WATER_STYLE_V    = 2,
	WATER_STYLE_GTA5 = 3
};

// Naked thunk defined in main.cpp. rwcore.h's declaration sits behind the
// inline-driver guard (#ifdef _D3D9_H_ block, skipped in this TU) and the
// definition in main.cpp is a bare one — plain C++ linkage, matched here.
void _rwD3D9RenderStateFlushCache(void);

// Lane G2 probe (envmap.cpp): throttled RT0/raster/Z snapshot at sky/env draws.
extern void SkyRTProbe(const char *site);

// ---- M5 caustics master gate (INI key, default ON) ----
// The ONE consumption of the caustics key in this file: the c17.y/z upload
// AND the foam-texture .gb caustic-channel bake both AND through here.
// Null-config -> ON (INI default 1) so a pre-init draw uploads the shipped
// values.
inline RwBool waterM5CausticsGate(void)
{
    return config ? config->waterCaustics : 1;
}

// Im3D TempBuffer (defined in main.cpp at the fixed SA addresses).
extern DWORD& TempBufferVerticesStored;
extern DWORD& TempBufferIndicesStored;
extern RwIm3DVertex* TempVertexBuffer;

// ============================================================================
// water_shared.h - role contract for the waterPipe.cpp split.
//
// Split from waterPipe.cpp (pure move: whole functions/entities, linkage-only
// edits). A definition that crosses a TU boundary drops its `static` and is
// declared extern below; no function body was edited.
//
// Owner map:
//   waterPipe.cpp       core: public water flags, style ids, style ->
//                       shader-entry resolution, the draw-state snapshot /
//                       restore (three-layer alpha/blend/depth block),
//                       waterPipe_init, waterPipe_setRenderState
//                       (orchestration) and waterPipe_restoreRenderState.
//   water_profile.cpp   WaterProfile rows: GTA5 profile, override merge and
//                       the compile-time profile self-check block.
//   water_upload.cpp    shader-constant upload: per-frame constant cache,
//                       WaterSetVS/PS, fingerprint, WaterSetDrawState (the
//                       state-owning body of the draw).
//   water_resources.cpp D3D resources: scene/depth copy RTs + cadence keys,
//                       detail/foam textures, SyncDevice, RT lifecycle,
//                       waterPipe_shutdown / ReleaseDefaultPoolResources.
//   water_body.cpp      water.dat body classification (table, grid, classify).
//
// File-local helpers stay `static` in their owner; only shared symbols are
// listed here.
// ============================================================================

// ---- defined in waterPipe.cpp (core) ----
extern float g_waterTime;
extern RwCamera *&ccamera;
extern IDirect3DDevice9 *g_d3dDevice;
extern bool s_pendingWaterValid;
int WaterShaderStyle(const void *ps);

// ---- defined in water_resources.cpp ----
extern IDirect3DTexture9 *g_sceneTexture;
extern IDirect3DTexture9 *g_depthTexture;
extern int g_depthWidth, g_depthHeight;
extern IDirect3DTexture9 *g_detailTex;
extern bool g_detailTexHasMips;
extern IDirect3DTexture9 *g_foamTex;
extern bool g_foamTexHasMips;
extern RwUInt32 s_depthCopyFrame;
extern int s_depthCopyW, s_depthCopyH;
extern IDirect3DSurface9 *s_depthCopyRT;
extern IDirect3DSurface9 *s_depthCopyDS;
extern IDirect3DTexture9 *s_depthCopyTex;
void InvalidateDepthCopy(void);
void SyncDevice(void);
void EnsureSceneTexture(int w, int h);
void EnsureDepthTexture(int w, int h);
void CopySceneToTexture(const D3DVIEWPORT9 &vp);
bool ScreenSizedTarget(const D3DVIEWPORT9 &vp);
void EnsureDetailNormalTex(void);
void EnsureFoamTex(void);

// ---- defined in water_upload.cpp ----
void InvalidateWaterConstCache(void);
void WaterSetDrawState(const D3DVIEWPORT9 &vp, void *ps, bool needRT,
                       bool depthValid, int tier, bool bodyOn,
                       unsigned char stages);

// ---- defined in water_profile.cpp ----
WaterProfile ApplyWaterOverrides(WaterProfile p, const WaterOverrides &ov);
WaterProfile WaterProfileForStyleExt(int style);

// ---- defined in water_body.cpp ----
bool WbClassifyFlush(void);
