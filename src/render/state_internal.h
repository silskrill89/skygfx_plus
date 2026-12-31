#ifndef SKYGFX_STATE_INTERNAL_H
#define SKYGFX_STATE_INTERNAL_H

#include "statecontract.h"

// Shared column-mapping tables, defined in statecontract.cpp. Internal to the
// state_* translation units; external consumers use stateD3D()/stateL1().
extern const D3DRENDERSTATETYPE kScD3D[SC_COUNT];
extern const RwRenderState kScL1[SC_COUNT];

#endif
