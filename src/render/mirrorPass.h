#pragma once

// mirrorPass.h - W7: CMirrors composite distortion fix (phase 2).
//
// Backport of the mirrorPass module from the expIV lineage
// (src/render/mirrorPass.cpp/.h, 799 L). Phase 1 landed the module
// structure (composite save/restore state block + composite entry);
// phase 2 adds the CMirrors::RenderMirrorBuffer hook (0x53EABA), the
// band fix (FFP force/leave), the depth/cull span guards, the gate
// chain and the trailing-quad guard (Im3D TempBuffer detection, with
// the game's 50 m sphere test kept only as a fallback).
//
// The fix itself: when the game takes its plain fullscreen mirror-blit
// branch, overdraw the same quad through Mirror_Composite.ps, which
// fetches CMirrors::pBuffer per pixel from the fragment NDC (the
// FusionFix mirrorPS1.asm port). Every other case falls through to the
// game's own output untouched.

// Composite overdraw entry (defined in mirrorPass.cpp). Returns true
// when the overdraw actually drew; false on a pre-flight bail (no
// shader / camera / raster / mirror buffer), or when a renderer fault
// was swallowed and the vanilla blit stands.
//
// Exported for the hook body (MirrorPass_RenderMirrorBuffer) and for
// out-of-module callers/tests; the hook calls it after the game's
// RenderMirrorBuffer returns and every gate passed.
bool MirrorPass_Composite(void);

// Explicit shader-latch reset: drops the cached composite pixel-shader
// handle and re-arms the lazy one-shot load, so the next composite
// re-creates it after a D3D9 device Reset. Kept for deliberate resets -
// correctness no longer depends on a caller: the one-shot c0/c1 constant
// shadow is keyed on the device it was captured from (and dropped in a
// lost/reset window), so a Reset invalidates it from inside the composite.
// The release-only Reset hook lives in postfx.cpp (PostFX_DeviceResetHook).
void MirrorResetShaderLatches(void);

// Hook install: InterceptCall(&orig, hook, 0x53EABA), called from
// main.cpp installDeferredHooks() after envmaphooks(). Idempotent
// (static latch), so a double install can never stack hooks.
void mirrorPass_init(void);
