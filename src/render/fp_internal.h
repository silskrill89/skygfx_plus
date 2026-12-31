// fp_internal.h - Forward+ internal contract shared by the fp_*.cpp TUs.
// Split from forwardplus.cpp (pure move): tile-grid constants, module-private
// globals and the cross-TU helpers. The public API stays in forwardplus.h.
#pragma once
#include <d3d9.h>
#include "forwardplus.h"

// Tile grid constants
#define FP_TILE_SIZE     16     // pixels per tile edge
#define FP_GRID_W        128    // tile grid width (power of 2, covers up to 2048px)
#define FP_GRID_H        128    // tile grid height
#define FP_MAX_LIGHTS    256    // max lights to collect per frame
#define FP_LIGHTS_PER_TILE 4    // RGBA8 = 4 channels
#define FP_MAX_LIGHTS_GPU 32    // max lights uploaded as PS constants (all game lights)

// Per-frame culling statistics. The array is DEFINED in debugmenu_ui.cpp
// (the BACKPORT stub surface the ImGui rows read); this module is the writer.
extern int g_fpStats[6];
#define FP_STAT_TILES_LIT    0   // tiles with >= 1 light
#define FP_STAT_TILES_FULL   1   // tiles pinned at the per-tile slot cap
#define FP_STAT_INSTANCES    2   // light instances tested (per tile per light)
#define FP_STAT_INST_OVER    3   // matches dropped once a tile hit the cap
// Slots 4/5 of the shared array are unused: the game caps CPointLights at
// MAX_GAME_LIGHTS (32), so a 1-based light index can neither reach the 255
// byte edge nor the 32-entry GPU constant array.

// Cross-TU definitions, owned by forwardplus.cpp (core). Only the symbols
// that cross a TU boundary lost their file-static linkage; the rest stayed
// static in the file that owns them.
extern IDirect3DTexture9 *g_fpIndexTex;
extern IDirect3DTexture9 *g_fpIndexTexB;
extern int g_fpCurrentBuffer;
extern IDirect3DBaseTexture9 *g_fpSavedTex5;
extern IDirect3DBaseTexture9 *g_fpBoundTex5;
extern bool g_fpTex5Saved;
extern ClusterLight g_fpLights[FP_MAX_LIGHTS];
extern int g_fpNumLights;
extern int g_fpRawCount;
extern unsigned char g_fpTileData[FP_GRID_W * FP_GRID_H * 4];
extern unsigned char g_fpTilesOver[FP_GRID_W * FP_GRID_H];
extern int g_fpGpuLightCount;
extern unsigned int g_fpConstFrame;
extern bool g_fpConstValid;
extern unsigned int g_fpConstCalls;
extern unsigned int g_fpConstUploads;
extern unsigned int g_fpConstReused;
extern bool g_fpGridOversize;

// Debug-overlay helpers (definitions in fp_debug.cpp).
void FpDbgReleaseVBs(void);
void FpDbgForgetVBs(void);
void FpUpdateDebugView(void);

// Cross-TU helpers, defined in the fp_*.cpp file named by their role.
void EnsureFPResources(IDirect3DDevice9 *dev, int screenW, int screenH);
void FpUploadOnRelease(void);
void FpRestoreStage5(IDirect3DDevice9 *dev);
void CollectLights(void);
void CullLightsToTiles(int screenW, int screenH,
                       const D3DMATRIX &viewMat, const D3DMATRIX &projMat);
bool UploadTileTexture(int buf);
bool FpGetTrustedScreenSize(int *w, int *h);
