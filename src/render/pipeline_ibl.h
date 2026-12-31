#pragma once
#include "skygfx.h"

// pipeline_ibl.h - role contract: the once-per-frame IBL buffer gate.
//
// RenderIBLBuffer() itself is owned by envmap.cpp (declared in skygfx.h).
// pipeline_ibl.cpp owns only the shared frame stamp that guarantees at most
// ONE IBL render per frame no matter which pipe asks first (buildings normally
// win; vehicles fill the gap when no PBR building draws). The stamp advances
// even when the camera gate defers, so nobody retries within the frame.
void pipeEnsureIBLBuffer(void);
