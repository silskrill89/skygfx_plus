#pragma once
#include "skygfx.h"

// pipeline_ambient.h - role contract: the shared timecycle ambient chain.
//
// pipeline_ambient.cpp owns every stage of the derivation (each stage has
// exactly ONE implementation):
//   1 TimecycleRead  2 ZeroGuard  3 NightCeiling  4 BaseFloor
//   4b VanillaGuard  5 PbrFloor
// plus the game-ambient frame cache and the [AmbChain] receipt.
//
// Public entry points stay declared in skygfx.h:
//   GetTimecycleAmbient / GetTimecycleAmbientRaw / GetTimecycleAmbientPBR /
//   GetLightsMult / UpdateTimecycleLighting.
// No other TU may re-implement a stage: add it here, next to the one it
// extends, and keep the never-below-vanilla law (stage 4b) last-but-one.
