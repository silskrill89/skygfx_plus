#ifndef SKYGFX_SHADOWCONTRACT_H
#define SKYGFX_SHADOWCONTRACT_H

#include "statecontract.h"

// ---------------------------------------------------------------------------
// W1: shadow render-state contract
//
// Gives shadowContractEnable (skygfx.h) its consumer: it wraps the game's
// CShadows passes in a StateTxn (statecontract.h) so the three render-state
// layers are captured on entry, canonicalised to a profile for the decal
// passes, and restored on exit - including when the pass faults (SEH).
//
// The static CShadows pass (CShadows::RenderStaticShadows, 0x708300) is hooked
// once at its ENTRY from ShadowContract_InstallHooks() (byte-verified prologue
// trampoline): one hook covers both callers, including the one SilentPatchSA
// redirects. The four call sites are still checked and logged (OK /
// RUNTIME-REDIRECT / MISMATCH) but a static site is never patched; stored sites
// are intercepted when verified. The stencil pass at 0x7113B0
// (CStencilShadows::RenderStencilShadows) is hooked through a byte-verified
// trampoline; the stencil/shade-mode/texture-raster block that StateTxn cannot
// see is saved and restored locally (L1/L2/L3, the same doctrine order as
// stateTxnEnd), and SP_ShadowVolume (the two-sided stencil encoding of the
// pass's front/back draws) is applied over the span after both captures, so
// the pass keeps its own per-draw setup and the restore still returns the
// pre-pass block.
//
// After the static decal pass the restore is followed by a re-assert of
// vanilla's exit state (VERTEXALPHAENABLE FALSE, ZWRITEENABLE TRUE -
// gta-reversed Shadows.cpp:644-645), because stateTxnEnd restores the
// pre-pass block instead. The stored pass keeps the plain restore: it
// early-outs before its exit writes, so pinning them would be wrong.
//
// Hooks stay installed once latched. Toggling shadowContractEnable off at
// runtime (debug menu) makes the contract a pass-through; toggling it on after
// an install-time skip needs a restart. In auto-enable mode (below) the
// session latch wins over the runtime toggle: the contract stays on.
//
// The runtime session gate accepts the explicit shadowContractEnable=1 key
// exactly like the install gate does, so the contract enters even when the
// persisted [Shadows] shadowMode=1 is present in the INI (the resolver only
// folds the legacy key into shadowMode when that key is absent, which left
// cfg=1 active=0 entered=0 and SP_ShadowVolume unreachable). When the key is
// off and auto-enable is not armed, install logs one bounded receipt naming
// both keys: "[ShadowContract] off: shadowContractEnable=%d shadowMode=%d".
//
// The stencil span carries a bounded receipt (no time throttle: the black
// mass can live inside one second): the first stencil-pass entries of each
// render frame log the live device block (blend, colour write, z, stencil,
// two-sided/CCW) and every SP_ShadowVolume column as dev/profile, the pass's
// mask composite (the CSprite2d::DrawRect call inside 0x7113B0) logs the
// colour write it inherits at the draw, and one [SV-SUM] line per frame
// totals the rest. The intercepted composite also passes its alpha through
// Shadows_DecalOpacity (shadows.h): the CRGBA at 0x71167F already carries the
// exe-scaled alpha written at 0x71163C-0x71165B, so the policy normalizes that
// pushed byte once (byte/255) and keeps the default path byte-identical. One
// bounded [DecalOpacity] receipt records the lever and the applied alpha.
// One [ShadowDark] line per frame with composites records the
// composite count, the alpha sum and the estimated cumulative darkening
// (1 - product of (1 - a/255)); the exe draws the composite exactly once per
// stencil pass, so no duplicate composite is ever skipped. The receipt runs
// before the depth/session gate, so a refused pass is recorded with its depth
// and the session decision.
// ---------------------------------------------------------------------------

// Read-only probe mode. When ShadowContract_InstallHooks is called with the key
// off (shadowContractEnable=0, no armed auto-enable) it still byte-verifies the
// mask composite call 0x71167F (E8->0x727B60, exact 5-byte check) and installs
// a read-only intercept that makes ZERO state writes and calls the original
// CSprite2d::DrawRect through: it only reads the live device state (blend, z,
// stencil, stage-0 COLOROP/ALPHAOP/args/texture+size+format, TEXTUREFACTOR,
// COLORVERTEX/DIFFUSEMATERIALSOURCE, alpha test, device pixel shader, the RW
// desired/applied[27] slots + latch + L1 VERTEXALPHAENABLE) and the CRGBA
// argument, and logs "[CMP2] site=71167F ..." plus the post-draw snapshot
// "[CMP2-POST] site=711684 ..." (call 0x71167F verified as E8->0x727B60 and
// its next instruction verified at 0x711684; both reads run on the hook's
// return, control flow untouched) with f=/draws= frame counts, for the first
// 16 composites, then one line per 2 s. Reads are SEH-guarded; a read fault
// still calls through. The contract spans, profiles ([SV-CMP], [SV-SUM],
// [ShadowDark], SP_ShadowVolume) are not installed or altered on this path,
// and the probe is not installed when the contract is on (its existing
// [SV-CMP]/[ShadowDark] receipts cover the draw).
//
// Legacy state sync (shadowContractEnable=0). Alongside the read-only [CMP2]
// probe the off path installs byte-verified entry trampolines at 0x7113B0
// (stencil pass, site=stencil) and at the two decal pass entries 0x708300
// (CShadows::RenderStaticShadows, site=decal_static) and 0x70A960
// (CShadows::RenderStoredShadows, site=decal_stored) (same prologue check as
// the contract hooks; mismatch leaves vanilla). ShadowLegacySync_hook and the
// decal hooks run the same reconcile and log bounded [LegacySync] receipts with
// the site tag (first 4 passes per site, then on-change at most once per 2 s).
// ShadowLegacySync_hook reconciles the states the vanilla pass writes
// (ALPHABLENDENABLE/VERTEXALPHAENABLE, SRCBLEND, DESTBLEND, ZWRITE, ZTEST,
// STENCILENABLE/FUNC/REF/MASK/WRITEMASK/FAIL/ZFAIL/PASS, SHADEMODE, CULLMODE,
// FOGENABLE, TEXTURERASTER) so L1/L2/L3 agree before the pass runs: the rw
// and driver caches follow the raw device truth, so the pass's RwRenderStateSet
// calls are real transitions instead of cache-hit no-ops. Stage-0 is parked
// non-NULL -> NULL even when L1 is already NULL, because RW 3.6's stage-0
// worker owns the VERTEXALPHAENABLE/ALPHABLENDENABLE alpha latch and would
// otherwise let the pass's VERTEXALPHA(TRUE) be a silent no-op. legacyFaithful
// bypasses the sync (trampoline only).
//
// Because RW 3.6 DEFERS every RwRenderStateSet / RwD3D9SetRenderState (0x7FC2D0)
// into a dirty list that only _rwD3D9RenderStateFlushCache (0x7FC200, resolved
// through the tree's RW wrapper and byte-verified once at its raw target)
// commits, every L1/L2 write the sync makes is followed by that flush BEFORE
// the raw L3 pin and before the device is read again (L1 -> L2 -> flush -> L3,
// the stateTxnEnd order); the L3 phase runs only after the list is committed,
// so a later pre-draw flush cannot push a stale desired[] value over a pin.
//
// The stage-0 texture-alpha latch [0xC9A4EC] is PROVEN 0 at pass entry: the
// real cache-different park first, read back after the flush (covering both
// the synchronous and the deferred stage-0 worker), and only when that cannot
// be proven does a scoped guarded write clear that single dword - with one
// one-shot [LegacySync] receipt naming the reason - so the exe's 0x71141B
// VERTEXALPHA(TRUE) queues ALPHABLENDENABLE=1 instead of being swallowed.
// No other raw address is written.
//
// One bounded [LegacySync] receipt per site (first 4 passes, then on-change at
// most once per 2 s; site=stencil|decal_static|decal_stored) records
// blend/src/dst/zw/zen/stencil as L1|L2|L3 before and after
// the sync plus the deferred-state evidence - latch before/after, L1
// VERTEXALPHAENABLE, desired[27], applied[27] and the dirty-list count - all
// folded into the same on-change signature, so the extension adds no extra
// line. The install logs a failure receipt and frees its trampoline if the
// entry patch does not verify as E9.
//
// Decal semantic force + [DecalFix]/[DecalState] (decal sites only). The
// reconcile syncs layers to device truth but never enforces semantics: when
// all three layers AGREE the decal state is wrong (e.g. blend 0|0|0), the sync
// is a no-op and the shadow decal draws opaque black (class-B ground blobs).
// Both decal sites therefore also force the minimum decal composite state,
// L1/L2 -> flush -> L3, on drift only: blend ON, SRCALPHA/INVSRCALPHA,
// ZWRITE OFF, ZENABLE ON (bits 0-4) and the alpha-test triple + fog at the
// values the pass itself declares at entry (bits 5-8: ALPHATESTFUNCTIONREF 0 /
// FOGENABLE FALSE, gta-reversed Shadows.cpp 0x708300:558-563 / 0x70A960:772-779;
// afunc ALWAYS so RW's VERTEXALPHA->ALPHATESTENABLE coupling cannot re-enable
// the test, alpha 0-ref cutout is visually identical to off under
// SRCALPHA/INVSRCALPHA). [DecalFix] records forced count, a per-column mask
// (bit i == table index i) and the after legs; [DecalState] records the
// pre-fix inherited alpha-test triple, rw func/ref, ZFUNC, stage-0 texture
// ops, texture factor and stage-0 texture under the same first-4/change-only
// gate. legacyFaithful bypasses all of it (trampoline only).
//
// Self-enable. main.cpp calls this when shadowContractEnable is ABSENT from the
// INI (not when it is present as 0: the key is a plain int with no tri-state, so
// an explicit 0 must stay authoritative). When armed, ShadowContract_InstallHooks
// still byte-verifies the static callee prologue, every call site and the
// 0x7113B0 prologue; only if the install
// verification passes is the contract enabled - and then only after a first-use
// depth-stencil probe (a stencil format must be bound; the device does not exist
// at install time). One receipt is logged on that decision. Every install byte
// check and the depth guard are unchanged by this path. Call before
// ShadowContract_InstallHooks().
void ShadowContract_SetAutoEnable(bool enable);

// Runs one shadow pass under the contract: re-entrancy guard, stateTxnBegin
// (SEH-contained: a capture fault releases the partial txn, drops the depth
// and runs the pass plain), pass() inside __try, stateTxnEnd in __finally
// (itself SEH-guarded because statecontract has none). pass may be NULL
// (no-op). Render thread only.
void ShadowContract_Run(StateProfile profile, const char *tag, void (*pass)(void));

// Hooks the static decal pass once at its callee entry (0x708300, prologue
// byte-verified before the trampoline is built) and intercepts the two stored
// call sites (0x53E0C8/0x53DDF2), each byte-verified as an E8 CALL to its
// expected target before anything is patched. The static call sites
// (0x53E0C3/0x53DDE4) are diagnostics only: each is logged as OK,
// RUNTIME-REDIRECT (file still E8->expected, another module redirected it,
// named from the runtime target) or MISMATCH (different build), and a
// mismatched site is never patched. Every site also logs one [HookChain]
// receipt at install time (runtime target, owner module+RVA, callthrough), so
// the wrap order with other ASIs is in the log even when a site is refused.
// Idempotent latch; gated on the facade's resolved mode
// (Shadows_ContractActive) or the legacy shadowContractEnable key - the alias
// main.cpp folds into shadowMode and the only signal available this early
// (install runs from DllMain, before afterStreamIni configures the facade) -
// or on the armed auto-enable probe. When the gate is off it installs only the
// read-only [CMP2] composite probe (never installed when the contract is on).
// Call from main.cpp installDeferredHooks().
void ShadowContract_InstallHooks(void);

#endif
