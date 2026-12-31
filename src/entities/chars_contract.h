#pragma once

#include "skygfx.h"

// chars_contract.h - ped span contract helpers shared across the chars_* TUs.
// chars_PedEntryContract / chars_PedExitContract stay declared in chars.h.

// Span close/ensure: defined in chars_contract.cpp, called by the render path
// (chars_renderPedAtomic) and the clump span wrapper.
void chars_pedSpanClose(void);
void chars_pedSpanAbort(void);
void chars_pedSpanEnsure(RpAtomic *atomic);

// Dual-pass leg writers: alpha-test pair and the zstate-owned ZWRITE leg.
void chars_setAlphaTestTwoLayer(RwUInt32 rwFunc, int ref);
void chars_setZWriteTwoLayer(RwBool on);
