// fp_debug.cpp - Forward+ debug overlay: tile-occupancy quads, legend and the
// full render-state save/restore around the fixed-function draws.
// Split from forwardplus.cpp (pure move); internal contract in fp_internal.h.
#include "../skygfx.h"
#include "../rw/gta.h"
#include "../core/diagnostics.h"
#include "forwardplus.h"
#include "fp_internal.h"
#include <d3d9.h>
#include <string.h>

// Debug overlay D3D resources live at the bottom of this file; forward-
// declared so a device reset can drop them with the rest of the FP resources.

// ============================================================================
// DEBUG OVERLAY — cluster/tile visualization (INI forwardPlusDebug)
//
// Ported from the sibling very-experimental lineage (forwardplus.cpp
// ForwardPlus_DrawClusterDebug) and adapted to THIS module's tile layout:
// one RGBA8 texel per tile holding up to FP_LIGHTS_PER_TILE (4) 1-based light
// indices, so a tile's occupancy is "number of non-zero channel bytes".
//
// forwardPlusDebug: 0 = off, 1 = tile overlay, 2 = tile overlay + legend.
// config->forwardPlusDebug is authoritative once the config is bound (the
// menu checkbox, F11 reload and save all land in that one field); the ini
// read is a first-load fallback only.
//
// Dispatching: call ForwardPlus_DrawClusterDebug() from the POST-RENDER
// stage (after the scene, before the next frame's cull). Behaviour is
// identical with forwardPlusDebug=0 (default): the function returns before
// touching D3D. All render state it sets is saved and restored.
// ============================================================================
#define FP_DBG_LEGEND 2   // view modes: 0 = off, 1 = tile overlay, 2 = + legend
#define FP_DBG_FVF    (D3DFVF_XYZRHW | D3DFVF_DIFFUSE)
#define FP_DBG_MAXQ   (FP_GRID_W * FP_GRID_H)
#define FP_DBG_LEGQ   16

struct FpDbgVertex {
	float x, y, z, rhw;
	D3DCOLOR diffuse;
};

// Occupancy ladder for the 4-slot tile, shared by the grid overlay and the
// legend so the two can never drift. Index = non-empty slots; entry 0 (empty)
// is fully transparent so lit tiles read first.
static const int g_fpCountRgb[5][3] = {
	{  0,   0,   0},   // empty (invisible)
	{  0,  80, 200},   // 1 light
	{  0, 190, 110},   // 2 lights
	{225, 200,  30},   // 3 lights
	{225, 110,  20},   // 4 lights
};

static IDirect3DVertexBuffer9 *g_fpDbgVB  = NULL;   // grid quads (DYNAMIC)
static IDirect3DVertexBuffer9 *g_fpDbgLeg = NULL;   // legend quads (DYNAMIC)
static int   g_fpDbgView = 0;
static bool  g_fpDbgInited = false;

int ForwardPlus_DebugView(void) { return g_fpDbgView; }

void FpDbgReleaseVBs(void)
{
	if(g_fpDbgVB){ g_fpDbgVB->Release(); g_fpDbgVB = NULL; }
	if(g_fpDbgLeg){ g_fpDbgLeg->Release(); g_fpDbgLeg = NULL; }
}

// Detach variant: drop the cached pointers WITHOUT a COM Release (the device
// may already be destroyed -- see FpDeviceTeardown).
void FpDbgForgetVBs(void)
{
	g_fpDbgVB = NULL;
	g_fpDbgLeg = NULL;
}

// [SkyGfx] forwardPlusDebug from the module's own ini (skygfx.asi ->
// skygfx.ini). -1 when it cannot be determined. FIRST-LOAD FALLBACK ONLY.
static int FpReadDebugViewOnce(void)
{
	char iniPath[MAX_PATH];
	if(!dllModule)
		return -1;
	DWORD n = GetModuleFileNameA(dllModule, iniPath, MAX_PATH);
	if(n == 0 || n >= MAX_PATH || n < 5)
		return -1;
	memcpy(iniPath + (n - 3), "ini", 3);
	return GetPrivateProfileIntA("SkyGfx", "forwardPlusDebug", 0, iniPath);
}

// Refresh g_fpDbgView. Plain int compare with config bound; no stat()/file
// read per frame, so a menu checkbox takes effect the same frame.
void FpUpdateDebugView(void)
{
	int v;
	if(config){
		v = config->forwardPlusDebug;
		if(v < 0) v = 0;
		else if(v > FP_DBG_LEGEND) v = FP_DBG_LEGEND;
	}else{
		// config not bound yet: one-shot ini fallback, first load only.
		if(g_fpDbgInited || !dllModule)
			return;
		v = FpReadDebugViewOnce();
		if(v < 0) v = 0;
		else if(v > FP_DBG_LEGEND) v = FP_DBG_LEGEND;
	}
	if(!g_fpDbgInited){
		g_fpDbgInited = true;
		g_fpDbgView = v;
		if(v && dbglog_first("fp_dbg_on"))
			dbglog("[ForwardPlus] debug view %d active (forwardPlusDebug)", v);
		return;
	}
	if(v != g_fpDbgView){
		g_fpDbgView = v;
		dbglog("[ForwardPlus] debug view -> %d", v);
	}
}

// TL, TR, BL, TR, BR, BL (two triangles; cull is disabled) of one screen quad.
static void FpDbgSetQuad(FpDbgVertex *v, float x0, float y0, float x1, float y1, D3DCOLOR c)
{
	v[0].x = x0; v[0].y = y0; v[0].z = 0.0f; v[0].rhw = 1.0f; v[0].diffuse = c;
	v[1].x = x1; v[1].y = y0; v[1].z = 0.0f; v[1].rhw = 1.0f; v[1].diffuse = c;
	v[2].x = x0; v[2].y = y1; v[2].z = 0.0f; v[2].rhw = 1.0f; v[2].diffuse = c;
	v[3].x = x1; v[3].y = y0; v[3].z = 0.0f; v[3].rhw = 1.0f; v[3].diffuse = c;
	v[4].x = x1; v[4].y = y1; v[4].z = 0.0f; v[4].rhw = 1.0f; v[4].diffuse = c;
	v[5].x = x0; v[5].y = y1; v[5].z = 0.0f; v[5].rhw = 1.0f; v[5].diffuse = c;
}

// One TRANSLUCENT screen quad for a tile (6 vertices, triangle list).
// repeats = non-empty slots (0..4); mark = 1 paints it as pinned at the cap.
// A triangle LIST (not a strip) is deliberate: consecutive quads in one strip
// are joined by bridge triangles, which would smear diagonals between tiles.
static void FpDbgQuad(FpDbgVertex *v, float x0, float y0, float x1, float y1,
                      int mark, int repeats)
{
	int li = (repeats < 0) ? 0 : (repeats > 4) ? 4 : repeats;
	D3DCOLOR c = mark
		? D3DCOLOR_ARGB(180, 255, 0, 0)   // full tile: red
		: D3DCOLOR_ARGB(li ? 110 : 0, g_fpCountRgb[li][0], g_fpCountRgb[li][1], g_fpCountRgb[li][2]);
	FpDbgSetQuad(v, x0, y0, x1, y1, c);
}

// Draw the tile overlay. Safe to call every frame; returns immediately when
// the debug view is off or Forward+ is disabled.
void ForwardPlus_DrawClusterDebug(void)
{
	FpUpdateDebugView();
	if(!g_fpDbgView) return;
	if(!config || !config->forwardPlusEnable) return;   // shader gate is closed

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;

	// Tile extents: prefer the device viewport (what the shader's VPOS math
	// actually sees); fall back to the trusted RsGlobal resolution.
	int vw = 0, vh = 0;
	D3DVIEWPORT9 vp;
	if(SUCCEEDED(dev->GetViewport(&vp)) && vp.Width >= 1 && vp.Height >= 1){
		vw = (int)vp.Width;
		vh = (int)vp.Height;
	}
	if(vw < 1 || vh < 1)
		FpGetTrustedScreenSize(&vw, &vh);
	if(vw < 1 || vh < 1) return;

	int tilesX = (vw + FP_TILE_SIZE - 1) / FP_TILE_SIZE;
	int tilesY = (vh + FP_TILE_SIZE - 1) / FP_TILE_SIZE;
	if(tilesX < 1 || tilesY < 1 || tilesX > FP_GRID_W || tilesY > FP_GRID_H) return;

	float tw = (float)vw / (float)tilesX;
	float th = (float)vh / (float)tilesY;
	if(!(tw > 1.0f) || !(th > 1.0f)) return;
	// Out of the FP_TILE_SIZE band: the quad grid would no longer match the
	// shader's floor(vpos / 16) binning. Skip rather than paint a lie.
	if(tw < FP_TILE_SIZE * 0.85f || tw > FP_TILE_SIZE * 1.15f ||
	   th < FP_TILE_SIZE * 0.85f || th > FP_TILE_SIZE * 1.15f){
		if(DiagThrottle("fp_dbg_tile"))
			dbglog("[ForwardPlus] debug overlay skipped: tile %.1fx%.1f px != %d px cull grid",
				tw, th, FP_TILE_SIZE);
		return;
	}

	if(!g_fpDbgVB || !g_fpDbgLeg){
		FpDbgReleaseVBs();
		if(FAILED(dev->CreateVertexBuffer(FP_DBG_MAXQ * 6 * sizeof(FpDbgVertex),
				D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, FP_DBG_FVF, D3DPOOL_DEFAULT, &g_fpDbgVB, NULL))){
			if(dbglog_first("fp_dbg_vb"))
				dbglog("[ForwardPlus] debug overlay: CreateVertexBuffer grid failed");
			return;
		}
		if(FAILED(dev->CreateVertexBuffer(FP_DBG_LEGQ * 6 * sizeof(FpDbgVertex),
				D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, FP_DBG_FVF, D3DPOOL_DEFAULT, &g_fpDbgLeg, NULL))){
			if(dbglog_first("fp_dbg_leg"))
				dbglog("[ForwardPlus] debug overlay: CreateVertexBuffer legend failed");
			FpDbgReleaseVBs();
			return;
		}
	}

	// ---- grid quads: one per tile, tinted by non-empty slot count ----
	int drawn = 0;
	FpDbgVertex *v;
	if(FAILED(g_fpDbgVB->Lock(0, 0, (void**)&v, D3DLOCK_DISCARD))){
		if(dbglog_first("fp_dbg_lock"))
			dbglog("[ForwardPlus] debug overlay: Lock grid VB failed");
		return;
	}
	for(int ty = 0; ty < tilesY; ty++){
		for(int tx = 0; tx < tilesX; tx++){
			if(drawn >= FP_DBG_MAXQ) break;
			const unsigned char *tile =
				&g_fpTileData[((ty * FP_GRID_W) + tx) * 4];
			int n = 0;
			for(int s = 0; s < FP_LIGHTS_PER_TILE; s++)
				if(tile[s]) n++;
			if(n == 0) continue;   // empty tile: its quad would be fully transparent
			float x0 = (float)tx * tw, y0 = (float)ty * th;
			FpDbgQuad(v + drawn * 6, x0, y0, x0 + tw, y0 + th,
			          (n >= FP_LIGHTS_PER_TILE && g_fpTilesOver[ty * FP_GRID_W + tx]) ? 1 : 0, n);
			drawn++;
		}
	}
	g_fpDbgVB->Unlock();
	if(!drawn) return;

	// ---- legend (mode >= 2): 1 / 2 / 3 / 4 light swatches ----
	int nleg = 0;
	if(g_fpDbgView >= FP_DBG_LEGEND){
		FpDbgVertex *lv;
		if(SUCCEEDED(g_fpDbgLeg->Lock(0, 0, (void**)&lv, D3DLOCK_DISCARD))){
			for(int li = 1; li <= 4; li++){
				D3DCOLOR c = D3DCOLOR_ARGB(220, g_fpCountRgb[li][0], g_fpCountRgb[li][1], g_fpCountRgb[li][2]);
				float ly0 = 12.0f + 18.0f * (li - 1), ly1 = ly0 + 14.0f;
				FpDbgSetQuad(lv + nleg * 6, 12.0f, ly0, 30.0f, ly1, c);
				nleg++;
			}
			g_fpDbgLeg->Unlock();
		}
	}

	// ---- draw: fixed-function XYZRHW quads, alpha blended, Z off ----
	// Raw device writes only, with every touched state saved and restored
	// exactly: the RW caches are bypassed on both ends, so after the restore
	// the device matches the (untouched) caches again. Shader/FVF/stream
	// bindings are saved/restored the same way, and Get* AddRefs are released.
	DWORD srLighting, srZEnable, srZWrite, srAlphaBlend, srSrcBlend, srDstBlend;
	DWORD srCull, srFog, srStencil, srAlphaTest, srSpecular;
	DWORD srColorOp, srColorArg1, srColorArg2, srAlphaOp, srAlphaArg1, srAlphaArg2;
	dev->GetRenderState(D3DRS_LIGHTING, &srLighting);
	dev->GetRenderState(D3DRS_ZENABLE, &srZEnable);
	dev->GetRenderState(D3DRS_ZWRITEENABLE, &srZWrite);
	dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &srAlphaBlend);
	dev->GetRenderState(D3DRS_SRCBLEND, &srSrcBlend);
	dev->GetRenderState(D3DRS_DESTBLEND, &srDstBlend);
	dev->GetRenderState(D3DRS_CULLMODE, &srCull);
	dev->GetRenderState(D3DRS_FOGENABLE, &srFog);
	dev->GetRenderState(D3DRS_STENCILENABLE, &srStencil);
	dev->GetRenderState(D3DRS_ALPHATESTENABLE, &srAlphaTest);
	dev->GetRenderState(D3DRS_SPECULARENABLE, &srSpecular);
	dev->GetTextureStageState(0, D3DTSS_COLOROP, &srColorOp);
	dev->GetTextureStageState(0, D3DTSS_COLORARG1, &srColorArg1);
	dev->GetTextureStageState(0, D3DTSS_COLORARG2, &srColorArg2);
	dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &srAlphaOp);
	dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &srAlphaArg1);
	dev->GetTextureStageState(0, D3DTSS_ALPHAARG2, &srAlphaArg2);

	IDirect3DVertexShader9 *prevVS = NULL;
	IDirect3DVertexDeclaration9 *prevDecl = NULL;
	IDirect3DVertexBuffer9 *prevVB = NULL;
	IDirect3DPixelShader9 *prevPS = NULL;
	IDirect3DBaseTexture9 *prevTex0 = NULL;
	DWORD prevFVF = 0;
	UINT prevVBOffset = 0, prevVBStride = 0;
	dev->GetVertexShader(&prevVS);
	dev->GetVertexDeclaration(&prevDecl);
	dev->GetFVF(&prevFVF);
	dev->GetStreamSource(0, &prevVB, &prevVBOffset, &prevVBStride);
	dev->GetPixelShader(&prevPS);
	dev->GetTexture(0, &prevTex0);

	dev->SetPixelShader(NULL);
	dev->SetVertexShader(NULL);
	dev->SetVertexDeclaration(NULL);
	dev->SetFVF(FP_DBG_FVF);
	dev->SetRenderState(D3DRS_LIGHTING, FALSE);
	dev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
	dev->SetRenderState(D3DRS_ZENABLE, FALSE);
	dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
	dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
	dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	dev->SetTexture(0, NULL);
	dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
	dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_CURRENT);
	dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_CURRENT);

	dev->SetStreamSource(0, g_fpDbgVB, 0, sizeof(FpDbgVertex));
	dev->DrawPrimitive(D3DPT_TRIANGLELIST, 0, drawn * 2);
	if(nleg > 0){
		dev->SetStreamSource(0, g_fpDbgLeg, 0, sizeof(FpDbgVertex));
		dev->DrawPrimitive(D3DPT_TRIANGLELIST, 0, nleg * 2);
	}

	// Restore (exact reverse of the saves above).
	dev->SetStreamSource(0, prevVB, prevVBOffset, prevVBStride);
	if(prevDecl){
		dev->SetFVF(0);
		dev->SetVertexDeclaration(prevDecl);
	}else{
		dev->SetVertexDeclaration(NULL);
		dev->SetFVF(prevFVF);
	}
	dev->SetVertexShader(prevVS);
	dev->SetPixelShader(prevPS);
	dev->SetTexture(0, prevTex0);
	if(prevVS) prevVS->Release();
	if(prevDecl) prevDecl->Release();
	if(prevVB) prevVB->Release();
	if(prevPS) prevPS->Release();
	if(prevTex0) prevTex0->Release();

	dev->SetRenderState(D3DRS_LIGHTING, srLighting);
	dev->SetRenderState(D3DRS_SPECULARENABLE, srSpecular);
	dev->SetRenderState(D3DRS_ZENABLE, srZEnable);
	dev->SetRenderState(D3DRS_ZWRITEENABLE, srZWrite);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, srAlphaBlend);
	dev->SetRenderState(D3DRS_SRCBLEND, srSrcBlend);
	dev->SetRenderState(D3DRS_DESTBLEND, srDstBlend);
	dev->SetRenderState(D3DRS_CULLMODE, srCull);
	dev->SetRenderState(D3DRS_FOGENABLE, srFog);
	dev->SetRenderState(D3DRS_STENCILENABLE, srStencil);
	dev->SetRenderState(D3DRS_ALPHATESTENABLE, srAlphaTest);
	dev->SetTextureStageState(0, D3DTSS_COLOROP, srColorOp);
	dev->SetTextureStageState(0, D3DTSS_COLORARG1, srColorArg1);
	dev->SetTextureStageState(0, D3DTSS_COLORARG2, srColorArg2);
	dev->SetTextureStageState(0, D3DTSS_ALPHAOP, srAlphaOp);
	dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, srAlphaArg1);
	dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, srAlphaArg2);

	if(DiagThrottle("fp_dbg_draw"))
		dbglog("[ForwardPlus] debug overlay: %d tiles (%dx%d grid, %dx%d view), lit=%d full=%d instances=%d over=%d",
			drawn, tilesX, tilesY, vw, vh,
			g_fpStats[FP_STAT_TILES_LIT], g_fpStats[FP_STAT_TILES_FULL],
			g_fpStats[FP_STAT_INSTANCES], g_fpStats[FP_STAT_INST_OVER]);
}
