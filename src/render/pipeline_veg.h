#pragma once

// ============================================================
// VEGETATION VS CONSTANT RESERVATIONS (contract only - nothing allocated)
//
// Shared VS register map of the wind/vegetation vertex shaders
// (ps2BuildingWindVS, xboxBuildingWindVS, buildingPBRVS):
//   c20  surfProps       buildingPBR only
//   c21  windPos         float2  global wind phase + object pos
//   c22  windIntensity   float   2.0 + 1.5 * CWeather::Wind
//   c23  windExt         float4  RESERVED - see below
//   c24-c27 worldMat     buildingPBR only
//   c29  shaderParams ; c30/c31 day/night ; c32-c35 texmat ; c36 eyePos ; c38 envmat
//
// c23 is RESERVED for the tree-wind extension, but NO CONTRACT IS LIVE: the
// former {heightScale, gustPhase, gustAmp, enable} layout and its owner note
// in treeWind.h were deleted together with the uploader
// (TreeWind_UploadWindExt, no longer in motion_fx.cpp). Today:
//   * no shader declares register(c23) for the wind family (grassSwayVS.hlsl
//     still lists it as "NOT read" - its :45 cross-reference is stale too),
//   * no C++ uploader exists, so there is neither a writer nor a reader.
// To revive it, declare the slot in the shader FIRST, restore the contract in
// treeWind.h (authoritative) and reserve it here naming the single writer.
// This file must NOT write c23 - a second writer would silently fight the
// treeWind lane. Until then this file deliberately allocates nothing.
//
// NO OTHER VEG SLOTS ARE RESERVED. veg-V6-wind.md (V6-W4/W5) wants per-tree
// wind vectors + blend frequencies and a grass timer, but no SM3.0 shader in
// this tree declares them: we do not create constants nobody reads. A lane
// that needs a slot declares it in the shader FIRST, then reserves it here
// naming the owner and the single writer.
//
// PS-space vegetation constants (TreeAlpha c1/c24) are a DIFFERENT constant
// space, owned by treeWind.cpp's TreeAlpha_Upload - no overlap with the
// pipeUploadPBR block below.
// ============================================================
