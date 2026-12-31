// ===========================================================================
// transparency.h - ped/entity transparency park-restore (W7 backport)
//
// LINEAGE
// -------
// E:/dev/dave/skygfx_plus_expIV/src/render/transparency.cpp was a 39-line
// depth-state helper: convenience 3-layer writers for the depth triple
// (ZENABLE/ZFUNC/ZWRITE), including Transparency_SetZEnabled, the call
// mirrorPass.cpp still names at :59-61 and :417. The config field
// transparencyEnable existed in that tree but had no draw-path consumer
// ("dead config even there" - docs/plans/imgui-full-recovery.md:34).
//
// This port keeps the three convenience writers and adds the park-and-restore
// window the doctrine asks for: the alpha-entity render pass is bracketed by
// Transparency_BeginDraw/EndDraw, which capture the 3-layer state, force the
// transparent configuration for the draws and replay the capture afterwards.
//
// CONTRACT
// --------
//   - Capture runs BEFORE the force writes any state; every layer the force
//     can touch is snapshotted: L1 rw cache (RwRenderStateGet), L2 RW D3D9
//     driver cache (RwD3D9GetRenderState) and L3 raw device
//     (IDirect3DDevice9::GetRenderState).
//   - EndDraw replays the capture per state as: L1 park-and-set pair, L2
//     park-and-set pair, L3 raw pin (the one park order of skygfx.h:1330-1339).
//     A captured layer split is replayed verbatim - never re-published into
//     the caches - except the reference ZWRITE guard (caches agree ON and the
//     device is OFF: the device leg is healed to the cache consensus).
//   - No allocation: file-scope POD storage, no C++ objects, no dynamic
//     initialisation, so the bodies stay SEH/C2712-safe and can be called
//     from inside a __try (the hook fences the orig draw with
//     __try/__finally).
//   - Nesting: the outermost BeginDraw owns the capture; inner pairs only
//     bump a depth counter, so an inner forceZDisabled request cannot leak a
//     half-restored window.
//   - Single render thread only (the d3d9 device is not thread safe here).
//   - Gated on Config.transparencyEnable: BeginDraw is a no-op when the lever
//     is off, EndDraw still balances a window opened while it was on (a menu
//     toggle mid-frame can never strand the capture).
//
// ROUTING receipt: the window routes one pass class (class 0 = alpha-entity
// list) in two modes (mode 0 = depth test on, mode 1 = force Z disabled); it
// forces blend ON / SRCALPHA / INVSRCALPHA / ADD, ZWRITE OFF and LESSEQUAL,
// and leaves alpha test and culling pass-through. One `[TranspRoute]` line per
// (mode, class) pair, 32 pairs max, emitted at window open.
// ===========================================================================
#pragma once

#include <rwcore.h>
#include <d3d9.h>

// ---------------------------------------------------------------------------
// Depth-triple convenience writers (the lineage surface, kept verbatim).
// Each routes through pipeDeviceStateSet so L1 rw cache / L2 RW driver cache
// / L3 raw device stay coherent (pipelinecommon.cpp doctrine). Safe with no
// device (no-op).
// ---------------------------------------------------------------------------
void Transparency_SetZEnabled(bool enabled);
void Transparency_SetZWrite(bool write);
void Transparency_SetZFunc(DWORD func);

// ---------------------------------------------------------------------------
// Park-and-restore window around transparent entity draws.
// Begin: capture the 3-layer depth/blend block, then force
//   ALPHABLEND=ON, SRC=SRCALPHA, DST=INVSRCALPHA, BLENDOP=ADD,
//   ZWRITE=OFF, ZFUNC=LESSEQUAL, ZENABLE=(forceZDisabled ? OFF : ON).
// End: replay the capture and disarm. Mandatory on every exit path that ran
// Begin; a no-op when no window is open.
// ---------------------------------------------------------------------------
void Transparency_BeginDraw(bool forceZDisabled);
void Transparency_EndDraw(void);

// True between an outermost BeginDraw and its EndDraw - the latch a caller
// can use to guarantee the pair survives a fault.
bool Transparency_IsOpen(void);

// ---------------------------------------------------------------------------
// Install the alpha-entity render intercept (idempotent, prologue-verified).
//
// Site: 0x553213 (absolute VA, rebased through DynBaseAddress), a tail jmp
// (E9) into 0x733F10 - the alpha-entity list renderer, verified by its
// prologue 56 8B 35 40 81 C8 00 (push esi; mov esi, [0xC88140] =
// m_alphaEntityList.next). The 0x733F10 body walks the list calling each
// object's visibility callback and tail-jumps to 0x733EC0 (the
// alpha-boat-atomic list renderer), which returns normally.
//
// The intercept replaces only the jmp's rel32 (the E9 opcode stays), so the
// hook receives the caller's return address exactly as the tail jmp would and
// a plain ret hands control back unchanged. Verification: the opcode must be
// E9, its target must be 0x733F10 and the target prologue must match byte for
// byte; every verification read is SEH-fenced, so a bad site fails closed
// instead of faulting. A mismatch skips the intercept (vanilla path kept,
// nothing corrupted) and logs the evidence. Gated on Config.transparencyEnable.
// ---------------------------------------------------------------------------
void Transparency_InstallHooks(void);
