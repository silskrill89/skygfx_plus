#ifndef SKYGFX_STATECONTRACT_H
#define SKYGFX_STATECONTRACT_H

#include "skygfx.h"

// ---------------------------------------------------------------------------
// W1: render-state contract (module)
//
// Backported from skygfx_plus_expIV src/render/statecontract.{h,cpp}. It names
// the render-state profiles the W1 state-integrity lanes (shadowContractEnable
// and friends) apply, captures the three state layers in a POD transaction and
// restores them. Consumers: coronaShield.cpp reads every profile through
// stateProfileValue(); shadowContract.cpp drives the transaction
// (stateTxnBegin / stateTxnBeginCapture / stateTxnEnd).
//
// THREE LAYERS (see pipeDeviceStateSet in pipelinecommon.cpp):
//   L1  rw cache        RwRenderStateSet / RwRenderStateGet
//   L2  RW D3D9 driver  RwD3D9SetRenderState / RwD3D9GetRenderState
//   L3  raw device      IDirect3DDevice9::SetRenderState / GetRenderState
//
// POD only, render thread only. No SEH - the source has none, and this port
// matches its structure.
//
// SCOPE NOTE: this header is the SINGLE definition of StateProfile/ScState;
// statecontract.cpp owns kScProfile. coronaShield.cpp used to carry a private
// SP_/SC_ subset with its own kScProfile (identical names, different
// numbering), so a TU including both headers could not compile. It now
// includes this header and reads every profile through stateProfileValue();
// coronaShield.cpp:103-115 records the by-value re-pointing of every former use.
// Do not reintroduce a local copy - two copies drift by construction.
// ---------------------------------------------------------------------------

enum StateProfile
{
	SP_Opaque,
	SP_Cutout,
	SP_Faded,
	SP_AdditiveGlow,
	SP_ScreenCopy,
	SP_FontHUD,
	SP_MenuWorld,
	SP_RadarAuthored,
	SP_WaterDepth,
	SP_PedSkinOpaque,
	SP_ShadowDecal,
	SP_FullscreenPass,
	SP_Multiply,
	// Shadow phase 2: stencil-volume pass (gta-reversed
	// CStencilShadows::RenderStencilShadows, 0x7113B0). Appended, not inserted,
	// so every existing ordinal keeps its value.
	SP_ShadowVolume,
	SP_COUNT
};

// Shadow profile surface: names the two shadow rows of kScProfile so a
// consumer (shadowContract.cpp today, the shadows module later) can reach
// them without hard-coding StateProfile ordinals. The rows stay in
// statecontract.cpp; this is only an id -> profile mapping.
//   SPID_DECAL  -> SP_ShadowDecal   C1-corrected composite (ZFUNC ALWAYS,
//                                    alpha test off, ALPHAREF 1, cull NONE,
//                                    blend SRCALPHA/INVSRCALPHA, ZWrite off)
//   SPID_VOLUME -> SP_ShadowVolume  two-sided stencil volume (cull NONE,
//                                    primary/CW ZFAIL INCR, CCW ZFAIL DECR,
//                                    masks -1, KEEP elsewhere, flat shade)
// The per-row evidence is in the kScProfile row comments.
enum ShadowProfileId
{
	SPID_DECAL,
	SPID_VOLUME,
	SPID_COUNT
};

enum ScState
{
	SC_BlendEnable,
	SC_SrcBlend,
	SC_DestBlend,
	SC_ZWrite,
	SC_ZEnable,
	SC_ZFunc,
	SC_AlphaFunc,
	SC_AlphaRef,
	SC_AlphaTestEnable,
	SC_BlendOp,
	SC_SepAlpha,
	SC_ColorWrite,
	SC_Cull,
	SC_FogEnable,

	// ---- extended block (shadow phase 2) ----
	// StateTxn still owns the base block only ([0, SC_BASE_COUNT)) so the
	// existing Begin/End behaviour is unchanged; the rollback receipt and
	// divergence loop stay base-only. The profile tables can carry this tail
	// for a profile that deliberately drives it (SP_ShadowVolume: two-sided
	// stencil volume); kScExtendedOwned in statecontract.cpp marks which
	// columns a profile owns, and unowned columns are never read or applied.
	// Q52: the txn block layer saves/restores owned extended columns in a
	// side table in state_txn.cpp (masked to owned columns, base arrays stay
	// base-sized). shadowContract.cpp also captures and restores the tail
	// with a local StencilBlock through pipeDeviceStateSet (L1 where a rw twin
	// exists, L2/L3 always). kScD3D/kScL1 in statecontract.cpp own the column
	// mapping; stateD3D()/stateL1() expose it.
	SC_BASE_COUNT,

	SC_StencilEnable,
	SC_StencilFunc,
	SC_StencilRef,
	SC_StencilMask,
	SC_StencilWriteMask,
	SC_StencilFail,
	SC_StencilZFail,
	SC_StencilPass,
	SC_StencilTwoSided,
	SC_StencilFuncCCW,
	SC_StencilFailCCW,
	SC_StencilZFailCCW,
	SC_StencilPassCCW,
	SC_ShadeMode,
	SC_TextureRaster,
	// ---- bias block (runtime-owned, shadow spans) ----
	// Appended AFTER SC_TextureRaster so ordinals 0..29 keep their values.
	// Values are float bit patterns, not counts: D3D9 applies the bias in units
	// of the depth buffer LSB (r). Runtime-owned - no profile row carries a
	// value and kScExtendedOwned never sets these bits; the shadow spans supply
	// them per pass. SC_COUNT == 32 is the documented cap (a DWORD mask).
	SC_DepthBias,	// 30  D3DRS_DEPTHBIAS            (float bits, units of r)
	SC_SlopeBias,	// 31  D3DRS_SLOPESCALEDEPTHBIAS (float bits)
	SC_COUNT
};

struct StateTxn
{
	DWORD l1[SC_BASE_COUNT];
	DWORD l2[SC_BASE_COUNT];
	DWORD l3[SC_BASE_COUNT];
	// One bit per base column, set only after that column has been FULLY
	// captured (L1 where kScL1 has a twin, L2, and L3 where the device read
	// succeeded). scCapture sets a bit at the end of its column, so a capture
	// that faults mid-column leaves the bit clear. stateTxnEnd restores only
	// the columns whose bit is set: an uncaptured column is still the zero
	// from scCapture's memset, and writing that back would push invalid L1/L2
	// values (SRCBLEND=0, CULLMODE=0, ZFUNC=0, ...) into the render state.
	// DWORD is enough: SC_BASE_COUNT is 14.
	DWORD captured;
	// l1/l2 need no further validity flags: a captured column always has L2,
	// and its L1 value exists exactly where kScL1 has a twin (both derivable
	// from the column). L3 depends on the device and on GetRenderState
	// succeeding, so it keeps one.
	bool l3Valid[SC_BASE_COUNT];
	StateProfile profile;
	const char *producer;
	// true when the txn only captured (stateTxnBeginCapture): no profile was
	// applied, so the span's own state setup is untouched and stateTxnEnd is a
	// pure restore.
	bool captureOnly;
	// CE-01: optional full-device state block. NULL on the hand-captured path
	// (the default, unchanged behaviour); non-NULL only when the txn was
	// opened with stateTxnBeginBlock. A D3D9 state block restores what the
	// 14-column ledger cannot name - texture stages, sampler states, streams,
	// shaders - and stateTxnEnd applies it, resyncs the caches from the
	// device and releases it. It is a DEFAULT-pool object: it must be
	// released before IDirect3DDevice9::Reset (StateContract_ReleaseDeviceBlocks).
	// Q37: currently INERT on every live path - stateTxnBeginBlock has 0 call
	// sites in the tree, so this stays NULL and the registry stays empty.
	// The block leg is complete and kept compiled for a future caller; see
	// the Q37 KEEP-INERT note on the block APIs below.
	IDirect3DStateBlock9 *block;
	// CE-01: optional pass label carried into the receipt (the pass table's
	// descriptor name). NULL keeps the receipt format byte-identical to the
	// pre-CE-01 one. Q37: currently INERT - stateTxnSetPass has 0 call sites,
	// so `pass` stays NULL and no receipt carries pass= today. When wired it
	// only reaches the End receipt (stateTxnEnd), not the Begin receipts that
	// already ran.
	const char *pass;
};

// pipeDeviceStateSet is owned by pipelinecommon.cpp and is already declared in
// skygfx.h:1399. The source statecontract.h repeated that declaration; it is
// omitted here so there is exactly one declaration of the L1/L2/L3 chokepoint.

const char *stateProfileName(StateProfile profile);
DWORD stateProfileValue(StateProfile profile, ScState state);
void stateProfileApply(StateProfile profile, const char *producer);
// Q51 runtime-owned override API (STATE_CONTRACT_DESIGN_SHADOW_PHASE2.md):
// columns flagged in kScRuntimeOwned (SC_DepthBias/SC_SlopeBias for the
// shadow profiles) take their value from the override instead of the static
// kScProfile table. ApplyOverride validates all cols, parks the values on
// L2, flushes the RW3.6 dirty queue, then pins L3.
bool stateProfileApplyOverride(StateProfile profile, const char *producer,
	const ScState *cols, const DWORD *values, int count);
void stateProfileClearOverride(StateProfile profile);
DWORD stateProfileTargetValue(StateProfile profile, ScState state);
bool stateProfileTargetValid(StateProfile profile, ScState state);
// Shadow profile accessors. StateContract_ShadowProfile returns the
// StateProfile for a ShadowProfileId, or NULL when which is out of range; the
// pointed-to value is static. StateContract_ApplyShadowProfile is the apply leg
// of the txn path, tagged with `tag` in the receipt. Restore is the caller's
// job: for capture + apply + restore use
//   StateTxn txn;
//   stateTxnBegin(txn, *StateContract_ShadowProfile(which), tag);
//   ... pass ...
//   stateTxnEnd(txn);
const StateProfile *StateContract_ShadowProfile(int which);
void StateContract_ApplyShadowProfile(int which, const char *tag);
// Capture the base block without applying any profile (shadow phase 2: the
// hooked pass keeps its own state setup; End restores exactly what was there).
void stateTxnBeginCapture(StateTxn &txn, const char *producer);
void stateTxnBegin(StateTxn &txn, StateProfile profile, const char *producer);
void stateTxnEnd(StateTxn &txn);
// Q37 STATUS: KEEP-INERT (dead-source-inventory.md §10 #8, design §2.8).
// stateTxnBeginBlock and stateTxnSetPass are fully implemented but have 0
// call sites in the tree today, so no txn ever opens a block. The Reset hook
// still calls StateContract_ReleaseDeviceBlocks (postfx_reset.cpp:174), which
// is safe and intentional: the live-block registry is empty, so it is a
// no-op until a caller opens a block. Keep the implementation compiled for a
// future caller, but do not assume any block is live: the rollback boundary
// stays the 14-column base ledger (rollback=14 keys=14, design §2.8).
//
// CE-01 state-block path. Begin captures the three-layer ledger AND a full
// D3D9 state block (IDirect3DStateBlock9::Capture); returns true when the
// block was captured. On a lost or absent device the block is NULL, the
// ledger is still captured, and End falls back to the ledger-only restore -
// the same fail-open shape as the rest of the render state code. No profile
// is applied here (SP_COUNT): capture + block only, unlike stateTxnBegin.
// A txn opened here MUST be ended with stateTxnEnd (it unregisters and
// releases the block). The block registry exists so a device Reset can
// release every live block first - a default-pool block alive across Reset
// makes Reset fail.
bool stateTxnBeginBlock(StateTxn &txn, const char *producer);
// Q37: INERT (0 callers). Name the pass this txn belongs to; the End receipt
// (state_release / state_restore / state_block_restore) then carries
// pass=<name>. Begin receipts already emitted cannot see it.
void stateTxnSetPass(StateTxn &txn, const char *pass);
// Q37: called from postfx_reset.cpp:174, but inert while no txn opens a block
// (the registry is empty, so this is a no-op). Release every live state block
// (call before IDirect3DDevice9::Reset or on the lost-device path). The
// owning txns keep their ledger data and End becomes a ledger-only restore;
// block fields are NULL afterwards.
void StateContract_ReleaseDeviceBlocks(void);
// Canonical reset (CE-01 reset half): re-author the canonical state after a
// device Reset or pipeline switch. Reuses pipeApplyWorldBaseline and the
// canonical profile row - it authors no new state list.
void StateContract_CanonicalReset(const char *tag);
// Column mapping for the extended block (SC_BASE_COUNT..SC_COUNT), including
// the runtime-owned bias block (SC_DepthBias/SC_SlopeBias).
// stateD3D returns D3DRS_FORCE_DWORD for a column that is not a D3D9 render
// state (SC_TextureRaster: restored via SetTexture, not SetRenderState).
D3DRENDERSTATETYPE stateD3D(ScState state);
RwRenderState stateL1(ScState state);
void stateContractSyncDeviceFromCache(const char *producer);
void stateContractSyncCacheFromDevice(const char *producer);
// CE-01: `pass` names the pass a receipt belongs to (NULL = no pass field, the
// pre-CE-01 format). The default keeps every existing call site unchanged.
void stateContractReceipt(const char *tag, const char *producer, StateProfile profile, const StateTxn *txn, int applied, const char *pass = NULL);

#endif
