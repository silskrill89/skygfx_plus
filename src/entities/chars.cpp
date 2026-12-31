#include "skygfx.h"
#include "diagnostics.h"
#include "chars.h"
#include "chars_shared.h"
RwRaster *sssBlurRasterA = nil;
RwRaster *sssBlurRasterB = nil;
int sssLastW = 0, sssLastH = 0;
bool s_frameAmbValid = false;
unsigned int s_pedAmbFrame = 0;	// frame tick for the [PedAmb] receipt
RwUInt32         s_cullDraw  = (RwUInt32)rwCULLMODECULLBACK;
CharsPedSpan s_pedSpan = { false, NULL, false };
RwRaster *s_resyncLastRaster = NULL;
IDirect3DTexture9 *s_resyncLastTex = NULL;

// ============================================================
// Init / Shutdown
// ============================================================
void chars_init(void)
{
	chars_InstallPedContract();
	dbglog("chars_init: SSS system ready");
}

// Release every DEFAULT-pool resource this module creates: the two SSS blur
// rasters (EnsureSSSRasters). Called from postfx's ReleaseDefaultPoolResources
// (the OnDeviceReset path), mirroring waterPipe_ReleaseDefaultPoolResources:
// a live losable object makes IDirect3DDevice9::Reset fail. EnsureSSSRasters
// runs every frame from chars_drawSSSBlur and rebuilds lazily, so this is safe
// to call repeatedly, before anything was created, and mid-frame.
void chars_ReleaseDefaultPoolResources(void)
{
	if(sssBlurRasterA){ RwRasterDestroy(sssBlurRasterA); sssBlurRasterA = nil; }
	if(sssBlurRasterB){ RwRasterDestroy(sssBlurRasterB); sssBlurRasterB = nil; }
	// Force EnsureSSSRasters to recreate even at the same size after reset.
	sssLastW = sssLastH = 0;
	// Device reset drops every DEFAULT-pool texture: the stage-0 resync guard
	// must not trust its last (now dead) pair.
	s_resyncLastRaster = NULL;
	s_resyncLastTex = NULL;
	// texdb's cached detail pointers name the same dead DEFAULT-pool resources;
	// it has no reset hook of its own, so the shared reset path forwards here
	// (declared locally: the texdb declarations live in skygfx.h, which is not
	// owned by this lane).
	{
		extern void texdb_ReleaseDefaultPoolResources(void);
		texdb_ReleaseDefaultPoolResources();
	}
	// Geometry alpha-probe results and the frame-ambient cache are no more
	// trustworthy than the rasters after a reset.
	chars_alphaProbeClear();
	s_frameAmbValid = false;
}

void chars_shutdown(void)
{
	chars_UninstallPedContract();
	chars_ReleaseDefaultPoolResources();
}
