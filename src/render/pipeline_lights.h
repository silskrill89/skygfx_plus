#pragma once
#include "skygfx.h"

// pipeline_lights.h - role contract: constant uploads for the light/material
// block. pipeline_lights.cpp owns the rw-cache -> VS/PS register writes:
//   pipeUploadZero / pipeUploadZeroPS / pipeUploadMatCol,
//   pipeUploadLightColor(+Force, +PS, +ForcePS),
//   pipeUploadLightDirection(+Force, +PS, +ForcePS, +Local, +Inv).
// All of them stay declared in skygfx.h (the public pipe API); this header
// only documents the role. The .cpp implements them as thin wrappers over
// pipeUploadLightCore()/pipeUploadZeroCore(). Register layouts are per-pipe contracts - see the
// register map in AGENTS.md before adding a new uploader here.
//
// pipeUploadLightCore() also owns the direct-light sanity receipt:
//   [PipeLights] n=.. dir0=(..) col0=(..) anyNaN=.. anyZero=..  once per 1 s
//   [PipeLightsFix] nan=..                                      once, on first sanitize
// All light uploads in the block route through the core, so the receipt sees
// every pipe path (building, vehicle, specular, neo).
