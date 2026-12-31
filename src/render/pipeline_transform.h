#pragma once
#include "skygfx.h"

// pipeline_transform.h - role contract: RW/D3D9 transform globals and the
// composed WVP path.
//
// pipeline_transform.cpp owns:
//   * the exe-side matrix globals below (definitions; other TUs already reach
//     them with their own local externs, kept for compatibility),
//   * the D3DX matrix thunks the game's RW 3.6 driver calls,
//   * RwToD3DMatrix / MakeProjectionMatrix / transpose (file-local),
//   * pipeGetComposedTransformMatrix (view/proj transpose cache + the
//     driver-projection desync guard), pipeGetCameraTransformMatrix,
//     pipeGetWorldMatrix, pipeGetLeedsEnvMapMatrix.
//
// Public entry points stay declared in skygfx.h (pipeGet*Matrix,
// RwToD3DMatrix, MakeProjectionMatrix). The globals are declared here because
// skygfx.h deliberately does not expose them.

extern D3DMATRIX &_RwD3D9D3D9ViewTransform;
extern D3DMATRIX &_RwD3D9D3D9ProjTransform;
extern D3DMATRIX &D3D9ViewProjTransform;
extern D3DMATRIX &D3D9Transform;
extern D3DMATRIX *&_RwD3D9ActiveViewProjTransform;
extern RwMatrix *&D3D9ActiveTransform;
extern D3DMATRIX D3D9WorldViewTransform;

// The game hooks this into RW's VS composed-transform path (main.cpp
// InjectHook 0x7646E0); waterPipe.cpp calls it directly with a parked
// D3D9ActiveTransform.
void _rwD3D9VSGetComposedTransformMatrix(void *transformMatrix);
