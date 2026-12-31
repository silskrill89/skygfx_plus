// ===========================================================================
// spriteFlushShield.h - sprite-flush state shield (W1-P5 phase 2)
//
// Backport of the flush-boundary shield subsystem from the sibling expIV
// checkout. Reference lineage (read-only):
//   E:/dev/dave/skygfx_plus_expIV/src/core/rw_fixes.cpp
//     - snapshot struct + capture ...................... lines  353-454
//     - depth-contract enforce ......................... lines  456-493
//     - ZWRITE cross-layer restore ..................... lines  495-523
//     - close / replay ................................. lines  525-677
//     - SpriteFlushIndexedDraw_hook ..................... lines  921-1447
//     - PostFxFlush_701FE9_hook ........................ lines 1775-1926
//
// PHASE 1 landed the POD snapshot, capture/close and the depth-contract pair.
// PHASE 2 adds the flush-boundary hook entries - the 0x70CF20 buffered-sprite
// flush's two draw call sites (0x70CF62 / 0x70CF9B) and the post-fx TempBuffer
// draw site (0x701FE9), all E8 calls to the shared primitive 0x734EA0 - plus
// the window-close canonical re-sync and SpriteFlushShield_InstallHooks().
// PHASE 3 extracts the blend/alpha block into SpriteBlendContract(), which
// sanitises every blend factor to 1..11 before the source-order replay.
// The hooks are NOT installed by this module: the main.cpp owner calls the
// install after the INI is loaded.
//
// CONTRACT (mirrors the source):
//   - Capture() runs BEFORE the sprite-flush force writes any state and
//     snapshots every layer the force can touch: L1 rw cache
//     (RwRenderStateGet), L2 RW D3D9 driver cache (RwD3D9GetRenderState) and
//     L3 raw device (IDirect3DDevice9::GetRenderState/GetTextureStageState).
//   - Close() runs on EVERY exit path - normal and faulted (the hooks wrap
//     the orig draw in __try/__finally). It replays the snapshot in the
//     source's order: blend enable, src, dst, zwrite, alphafunc, alpharef,
//     colour write, separate-alpha blend, blend op, zenable, zfunc, then the
//     canonical depth contract. The phase-1 extras (stage-0 raster, texture
//     stages 0-7, FVF/stream/indices) replay after that block because the
//     source has no order for them and none of them touches depth.
//   - No allocation: file-scope POD storage only, no C++ objects and no
//     dynamic initialisation, so the bodies stay SEH/C2712-safe inside a
//     __try in the (later) hooks.
//   - Single render thread only (the d3d9 device is not thread safe here).
//   - When captured layers disagree, the caches are the single source and the
//     split is NEVER re-published (the ZWRITE guard is the source's rule; the
//     stage-0 replay follows the same doctrine).
// ===========================================================================
#pragma once

#include <rwcore.h>
#include <d3d9.h>

enum { SPRITE_FLUSH_TEXTURE_STAGES = 8 };

// One texture stage's blend ops/args, captured raw from the device:
// D3DTSS_COLOROP / COLORARG1 / COLORARG2 / ALPHAOP / ALPHAARG1 / ALPHAARG2.
// There is no RwD3D9GetTextureStageState wrapper in this tree, so only the
// raw device layer can be read; close writes the captured value into the RW
// driver cache (park-and-set) and the raw device.
struct SpriteFlushStageState
{
	DWORD colorOp;
	DWORD colorArg1;
	DWORD colorArg2;
	DWORD alphaOp;
	DWORD alphaArg1;
	DWORD alphaArg2;
};

// Stream-0 / index-buffer / FVF snapshot. GetStreamSource and GetIndices each
// AddRef once at capture; Close() replays them and Releases, so the pair is
// balanced on every close path (including the no-device path, which releases
// without replaying).
struct SpriteFlushGeometryState
{
	DWORD fvf;
	IDirect3DVertexBuffer9 *stream0;
	UINT stream0Offset;
	UINT stream0Stride;
	IDirect3DIndexBuffer9 *indices;
};

// The captured sprite-flush state, one block per doctrine layer. Field names
// follow the expIV source (blendEn/srcBlend/dstBlend/zwrite/alphaFunc/
// alphaRef/colorWrite/sepAlpha/blendOp/zenable/zfunc + the drv* and rw*
// mirrors) so a later phase can diff against rw_fixes.cpp directly.
struct SpriteFlushState
{
	// ---- L3 raw device (the value the rasteriser actually used) ----
	DWORD blendEn, srcBlend, dstBlend, zwrite, alphaFunc, alphaRef;
	DWORD colorWrite, sepAlpha, blendOp;
	DWORD zenable, zfunc;			// depth pair (captured verbatim)
	DWORD alphaTest;			// D3DRS_ALPHATESTENABLE (raw-only extra)

	// ---- L2 RW D3D9 driver cache ----
	DWORD drvBlendEn, drvSrcBlend, drvDstBlend, drvZwrite;
	DWORD drvAlphaFunc, drvAlphaRef, drvColorWrite, drvSepAlpha, drvBlendOp;
	DWORD drvZenable, drvZfunc;		// depth pair (captured verbatim)
	DWORD drvAlphaTest;			// D3DRS_ALPHATESTENABLE (raw-only extra)

	// ---- L1 rw cache ----
	RwUInt32 rwBlendEn, rwSrcBlend, rwDstBlend, rwZwrite;
	RwUInt32 rwAlphaFunc, rwAlphaRef;
	RwUInt32 rwZtest;			// ZENABLE's rw twin
	RwRaster *rwStage0Raster;		// rwRENDERSTATETEXTURERASTER

	// ---- phase-1 extras ----
	SpriteFlushStageState stage[SPRITE_FLUSH_TEXTURE_STAGES];
	SpriteFlushGeometryState geom;
};

// Snapshot every layer before the flush force. Depth-counted: a nested force
// increments the depth and keeps the outermost snapshot as the undo.
void SpriteFlushShield_Capture(void);

// Replay the snapshot (source order) and disarm one depth level. Mandatory on
// every exit path that ran Capture(); only the outermost close replays. It owns
// a POD-only __try/__except (C2702: no __except may sit in the caller's
// __finally), so a fault during unwind cannot terminate the process - the
// geometry AddRef pairs are released on every path.
void SpriteFlushShield_Close(void);

// True while any Capture() is still open (depth > 0) - the latch the hooks and
// the producer predicate use.
bool SpriteFlushShield_IsOpen(void);

// Belt-and-braces depth contract: cheap early-out on two device reads, then
// ZENABLE=TRUE / ZFUNC=LESSEQUAL through pipeDeviceStateSet (L1+L2+L3).
// ZWRITE is deliberately not touched (the caller owns the ZWRITE restore).
void SpriteEnforceDepthContract(void);

// Replay a captured ZWRITEENABLE through L1+L2+L3 with the cross-layer
// disagreement guard (caches agree ON + device OFF -> heal the device leg;
// every other combination replays verbatim).
void SpriteRestoreZWrite(DWORD devZw, DWORD drvZw, RwUInt32 rwZw);

// Blend/alpha contract: sanitise every captured blend factor into the
// fixed-function legal range 1..11 (rwBLENDZERO..rwBLENDSRCALPHASAT /
// D3DBLEND_ZERO..D3DBLEND_SRCALPHASAT) and replay the block in the source's
// order: blend enable, src, dst, zwrite, alphafunc, alpharef, colour write,
// separate-alpha blend, blend op. Called by Close() before the depth pair.
void SpriteBlendContract(void);

// Install the flush-boundary hooks: 0x70CF62 / 0x70CF9B (the 0x70CF20 sprite
// flush's draw sites) and 0x701FE9 (post-fx TempBuffer draw), each verified
// as an E8 call to 0x734EA0 before its intercept. A mismatch on the 0x70CF20
// pair skips BOTH of its intercepts; 0x701FE9 is verified independently
// (vanilla path kept, nothing corrupted). Gated on Config.rwFixesEnable; the
// runtime capture/close pair is gated on Config.spriteFlushShield.
// Idempotent (one-shot).
void SpriteFlushShield_InstallHooks(void);
