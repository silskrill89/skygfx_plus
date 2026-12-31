// depthhook.h - DEPTH HOOK REMOVED - deferred indefinitely.
//
// Removed 2026-12-20 by user decision: the INTZ direct-binding depth hook
// (SetDepthStencilSurface/Reset vtable interception, INTZ substitution,
// Suspend/Restore window, MSAA latch, sampler scrubbing) only caused bugs, so
// the feature and its `depthHookEnable` option are gone.
//
// Since 2026-12-26 (depth dedupe) this API is a pure FORWARDING LAYER: the
// depth source state (src none/intz/prepass, alias pair, ownership flag and
// generation, copy fallback) is owned by postfx_depth.cpp (postfx_internal.h
// seam, PostFX_DepthSource/PostFX_SelectDepthSource). Every accessor answers
// from that owner and does NO device work. Observable behaviour is unchanged
// while the hook is removed: no hook is armed, no INTZ resource is created,
// and the accessors report "unavailable"/NULL/0. The real non-hooking depth
// source is depthPrepass.cpp (quarter-res prepass, published as the
// g_ssaoDepthTex alias).
//
// Contracts per accessor (do not loosen):
// - IsDepthUnavailable/GetDepthTexture/GetDepthSurface answer about INTZ
//   ONLY - they must ignore the prepass alias. postfx_ssao.cpp:131 gates its
//   legacy standalone-INTZ creation on the "unavailable" answer; a
//   prepass-aware answer would resurrect that dead path and make it
//   overwrite the prepass alias.
// - Suspend/Restore are no-ops and nest/unbalance harmlessly; consumer
//   brackets stay where they are.
// - RegisterIntzRecreateCallback stores the fn NOWHERE and never fires it
//   (kept for the postfx_ssao.cpp:48 call site).

#pragma once

#include <d3d9.h>

// INTZ surface and texture. Kept for consumers that still reference the
// globals; both are always NULL now. Owned state lives in postfx_depth.cpp.
extern IDirect3DTexture9 *g_intzTex;
extern IDirect3DSurface9 *g_intzSurf;

// DEPTH HOOK REMOVED - deferred indefinitely. No-op.
void DepthHook_Install(IDirect3DDevice9 *device);

// DEPTH HOOK REMOVED - deferred indefinitely. No-ops: Suspend/Restore no
// longer touch device state, so nested or unbalanced calls are harmless.
void DepthHook_Suspend(void);
void DepthHook_Restore(void);

// DEPTH HOOK REMOVED - deferred indefinitely. No-op (postfx_depth.cpp owns
// alias lifetime; the producer clears its alias before freeing).
void DepthHook_ReleaseResources(void);

// Forwards to PostFX_DepthAliasGeneration(): 0 unless an INTZ pair is the
// aliased source (always 0 while the hook is removed).
unsigned DepthHook_IntzGeneration(void);

// DEPTH HOOK REMOVED - deferred indefinitely. INTZ-only answer: true whenever
// no complete INTZ pair is the live source - even while the prepass alias is
// live. Consumers therefore skip INTZ/depth setup instead of retrying.
bool DepthHook_IsDepthUnavailable(void);

// DEPTH HOOK REMOVED - deferred indefinitely. Forwarded: hand out the INTZ
// pair only (never the prepass alias); NULL when none. When `generation` is
// non-NULL it receives PostFX_DepthAliasGeneration().
IDirect3DTexture9 *DepthHook_GetDepthTexture(unsigned *generation);
IDirect3DSurface9 *DepthHook_GetDepthSurface(unsigned *generation);

// DEPTH HOOK REMOVED - deferred indefinitely. The callback is stored nowhere
// and never fired.
typedef void (*DepthHookIntzRecreateFn)(unsigned newGeneration);
void DepthHook_RegisterIntzRecreateCallback(DepthHookIntzRecreateFn fn);
