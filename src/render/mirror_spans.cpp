// ============================================================
// mirror_spans.cpp - FFP band fix + the hook's shared span exit.
//
// Split out of mirrorPass.cpp (whole functions moved verbatim; the only
// edits are linkage-only: the cross-TU entries lost their `static`).
// Owns the FFP force/leave pair and MirrorPass_SpanExit, the ONE
// normal-exit sequence shared by every hook return path.
// Shared surface: mirror_internal.h.
// ============================================================

#include "skygfx.h"
#include "mirror_internal.h"

// Defined in mirror_state.cpp (state-integrity receipt). Not carried in
// mirror_internal.h - local-declaration idiom, same as
// _rwD3D9RenderStateFlushCache in mirror_state.cpp.
void MirrorState_ReceiptEnd(const MirrorDepthSnap *key);

// ============================================================
// Band fix (test-4, docs/plans/2026-10-31-test4/band-forensics.md).
//
// ROOT CAUSE: the vanilla fullscreen blit of CMirrors::pBuffer - the
// else-branch quad inside CMirrors::RenderMirrorBuffer (exe-verified:
// RwIm2DRenderIndexedPrimitive 0x734EA0 called at ~0x72627F, 5 cdecl
// args; Mirrors.cpp:167-179) - is a VANILLA FFP Im2D draw, but it
// executes with whatever object-pipe shaders the mirror pre-pass left
// device-bound: CMirrors::BeforeMainRender (Main.cpp:4230) renders
// RenderScene() into pBuffer through our Xbox building pipe, and
// nothing between that span and this blit unbinds shaders
// (start-of-frame + DefinedState are FFP-only). An RHW screen-space
// quad processed by the building VS projects to an arbitrary screen
// region: the horizontally-seamed mirrored-world band drawn at frame
// end.
//
// SPAN SAFETY (exe-verified 2026-10-31): RenderMirrorBuffer (0x726090)
// does NOT call RenderScene (0x53DF40) - the reflected-world render is
// OUTSIDE this hook's span. The span's only draws are vanilla FFP
// consumers: the blit (0x72627F) and the trailing stadium-quad Im3D
// triplet (0x7EF450/0x7EF550/0x7EF520, jmp-skipped on the else-branch);
// the only code between hook entry and the blit writes render states
// (0x734650 helper + inline writes at 0x726260-0x72627E) and binds no
// shader. Forcing FFP at entry therefore cannot starve a shader-owning
// draw, and it simultaneously repairs the 8-track screens / stadium
// quad (forensics §4 secondary variant) and the composite overdraw
// (its own Im2D quad previously ran through the same stale VS).
//
// FIX (W1/W5 leave-FFP idiom, main.cpp leave-FFP sites): force FFP at
// hook entry - BEFORE the vanilla blit executes - via raw
// SetVertexShader(NULL)/SetPixelShader(NULL) + the RW value-compare
// cache seeds 0x8E2448/0x8E244C = NULL, and LEAVE FFP on every exit:
// the captured handles are NOT re-bound (they ARE the defect), and
// every shader-owning consumer re-binds at its own callback entry
// (buildingPipe.cpp per-atomic RwD3D9SetVertexShader). The
// AddRef/Release pairing of the captured handles is the state
// contract; re-binding them would re-create the band for every
// vanilla FFP draw that follows (RenderScene's clouds draw first).
// ============================================================
void
MirrorPass_ForceFFP(void)
{
	if(d3d9device){
		d3d9device->SetVertexShader(NULL);
		d3d9device->SetPixelShader(NULL);
	}
	*(void**)0x8E2448 = NULL;	// _rwD3D9LastVertexShaderUsed
	*(void**)0x8E244C = NULL;	// _rwD3D9LastPixelShaderUsed
}

// Leave-FFP exit: re-assert the force (idempotent - nothing in the span
// binds a VS, and the composite's PS is already cleared through the rw
// cache by MirrorPass_CompositeRestore) and release the AddRef'd
// captures taken at entry (NULLs on frames without a capture - no-op).
static void
MirrorPass_LeaveFFP(IDirect3DVertexShader9 *staleVS,
                    IDirect3DPixelShader9 *stalePS,
                    IDirect3DBaseTexture9 *staleS0)
{
	MirrorPass_ForceFFP();
	if(staleVS) staleVS->Release();
	if(stalePS) stalePS->Release();
	if(staleS0) staleS0->Release();
}

// Fault-safe release of one AddRef'd capture. Clears the slot BEFORE the
// Release so a faulting Release can never be retried (double-release) and a
// fault in the release itself cannot terminate the unwind. Used by the
// fault exit below: the captures are Get* AddRef'd handles and must be
// released on every path, fault included.
static void
MirrorPass_ReleaseCaptureGuarded(void **slot)
{
	if(!slot || !*slot)
		return;
	IUnknown *p = (IUnknown*)*slot;
	*slot = NULL;
	__try {
		p->Release();
	} __except(EXCEPTION_EXECUTE_HANDLER){
		// A handle whose Release faults is dropped, never re-released.
	}
}

// Fault exit: the orig-call __finally path. Same balance as SpanExit (leave-
// FFP + depth End + cull re-assert + receipt End) but SEH-guarded and with
// the capture releases done FIRST via the guarded helper, so a device call
// faulting during unwind can neither terminate the process nor leak the
// AddRef'd stale VS/PS/s0 handles. The release handles are passed by value;
// the caller does not touch them after the fault.
void
MirrorPass_FaultExit(IDirect3DVertexShader9 *staleVS,
                     IDirect3DPixelShader9 *stalePS,
                     IDirect3DBaseTexture9 *staleS0,
                     const MirrorDepthSnap *depthSnap, bool depthSnapValid,
                     RwUInt32 savedCull)
{
	void *vs = (void*)staleVS;
	void *ps = (void*)stalePS;
	void *s0 = (void*)staleS0;
	MirrorPass_ReleaseCaptureGuarded(&vs);
	MirrorPass_ReleaseCaptureGuarded(&ps);
	MirrorPass_ReleaseCaptureGuarded(&s0);
	__try {
		MirrorPass_ForceFFP();
		MirrorPass_DepthScopeEnd(depthSnap, depthSnapValid);
		pipeExitCullMode(savedCull);
		MirrorState_ReceiptEnd(depthSnap);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("mirror_fault_exit"))
			dbglog("[MirrorPass] fault-exit span balance FAULT code=0x%08X",
				GetExceptionCode());
	}
}

// ============================================================
// The ONE normal-exit sequence of the hook, shared by every early return
// and the fallthrough tail (5 call sites):
//   - leave-FFP: re-assert the force + release the entry captures,
//   - close the depth span (authoritative repair of the depth trio),
//   - re-assert the cull mode.
// Factoring it keeps all five paths balanced by construction - a future
// exit path can no longer forget one of the three legs. The orig-call
// fault path is separate (see its __finally: it balances depth + cull but
// deliberately does not touch the FFP captures during unwind).
// ============================================================
void
MirrorPass_SpanExit(IDirect3DVertexShader9 *staleVS,
                    IDirect3DPixelShader9 *stalePS,
                    IDirect3DBaseTexture9 *staleS0,
                    const MirrorDepthSnap *depthSnap, bool depthSnapValid,
                    RwUInt32 savedCull)
{
	MirrorPass_LeaveFFP(staleVS, stalePS, staleS0);
	MirrorPass_DepthScopeEnd(depthSnap, depthSnapValid);
	pipeExitCullMode(savedCull);
	// State-integrity receipt: compare the pre-span device snapshot with the
	// state the main view receives AFTER the depth and cull guards have run.
	MirrorState_ReceiptEnd(depthSnap);
}
