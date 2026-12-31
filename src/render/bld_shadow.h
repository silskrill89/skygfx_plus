#pragma once
#include "bld_shared.h"

// bld_shadow.h - extended shadow receipt (bld_shadow_in/out): snapshot,
// drift mask, capture and the replaceable formatter.

enum {
	BLDSH_STEN, BLDSH_STFUNC, BLDSH_STREF, BLDSH_STMASK, BLDSH_STWMASK,
	BLDSH_STFAIL, BLDSH_STZFAIL, BLDSH_STPASS,
	BLDSH_ZEN, BLDSH_ZFUNC, BLDSH_ZWRITE,
	BLDSH_BLEN, BLDSH_SRC, BLDSH_DST, BLDSH_BOP,
	BLDSH_SEPA, BLDSH_SRCA, BLDSH_DSTA, BLDSH_BOPA, BLDSH_CWR,
	BLDSH_ATEN, BLDSH_ATREF, BLDSH_ATFUNC,
	BLDSH_COUNT
};
// Small POD snapshot: everything a receipt can format. No methods, no
// ownership - safe to pass across the hook boundary.
struct BldShadowSnapshot {
	DWORD dev[BLDSH_COUNT];	// L3 raw device
	DWORD drv[BLDSH_COUNT];	// L2 RW driver cache
	RwUInt32 rwZWrite, rwCull, rwVtxAlpha, rwAlphaFunc, rwAlphaRef;	// L1
	bool valid;
};
// Receipt sink. buildingPipe captures the state and calls this; shadows.cpp
// takes ownership of the formatting by assigning its own function:
//   extern void (*g_bldShadowReceiptFn)(const BldShadowSnapshot *,
//                                       const BldShadowSnapshot *, const char *);
// The prev snapshot is NULL when no entry snapshot was taken this call.
typedef void (*BldShadowReceiptFn)(const BldShadowSnapshot *s,
                                   const BldShadowSnapshot *prev,
                                   const char *tag);
unsigned bldShadowDriftMask(const BldShadowSnapshot *s);
extern BldShadowReceiptFn g_bldShadowReceiptFn;
void bldShadowCapture(BldShadowSnapshot *s);
void bldShadowLog(const char *tag, const BldShadowSnapshot *s, const BldShadowSnapshot *prev);

// Bounded [BldShadow] building-draw state-change receipt. Observational only:
// this TU writes no render state, so the line reports what the building
// callbacks hand in and out. Call after each snapshot; emits once per change
// of the 23 device states, shadow mode or bound stage-0 texture, capped at
// BLDSH_TOGGLE_CAP lines per session:
//   [BldShadow] in=<stencil enable before> out=<stencil enable now>
//               mode=<config->shadowMode> mask=<L2-vs-L3 state drift mask>
//               tex=<device stage-0 texture>
enum { BLDSH_TOGGLE_CAP = 64 };
void bldShadowNoteState(const BldShadowSnapshot *s);
