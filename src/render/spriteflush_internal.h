// ===========================================================================
// spriteflush_internal.h - cross-TU interface for the sprite-flush shield
// split: spriteFlushShield.cpp (core) / spriteflush_state.cpp /
// spriteflush_camera.cpp / spriteflush_consensus.cpp.
//
// The split moves whole functions verbatim; the only edits are linkage: the
// entities declared here lost their `static` so another TU can reach them.
// The public API stays in spriteFlushShield.h.
// ===========================================================================
#pragma once

#include "spriteFlushShield.h"

// Camera snapshot for the flush boundary (defined in spriteflush_camera.cpp,
// the owner of the restore).
extern RwCamera *s_flushCapCurCam;
extern RwCamera *s_flushCapSceneCam;

// Internal entries - exactly one definition each:
void spriteFlushShieldReplay(void);		// spriteflush_state.cpp
void spriteFlushCameraRestore(void);		// spriteflush_camera.cpp
void spriteFlushReapplyConsensus(void);		// spriteflush_consensus.cpp
void spriteFlushEntryDepthContract(void);	// spriteflush_camera.cpp
