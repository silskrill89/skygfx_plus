#pragma once

#include "skygfx.h"
#include "PC_GrassRenderer.h"

extern "C" {
	extern float &CTimer__ms_fTimeStep;
	extern float &CWeather__Wind;
	extern CVector& CWeather__WindDir;
}

// NOTE: PPTriPlant, the PPTRIPLANT_* sizes and CGrassRenderer are declared in
// PC_GrassRenderer.h / PC_PlantsMgr.h. They used to be duplicated here verbatim,
// which made this header impossible to include (redefinition of bool8,
// PPTriPlant and CGrassRenderer in the same translation unit).
//
// config->grassInstancing (read in CGrassRenderer::DrawTriPlants):
//   0 (default) - the original per-plant path: every plant restores the
//                 atomic frame matrix after rendering and the near-fade test
//                 takes a square root per plant.
//   1           - enables the CPU-side fast path in the same renderer:
//                 * the frame matrix restore is done once per TriPlant
//                   instead of once per plant (RwFrameTranslate with
//                   rwCOMBINEREPLACE rewrites every field the next plant
//                   reads, so the intermediate restores were redundant);
//                 * the near-fade cull compares squared distances, skipping
//                   one sqrt per plant (falls back to the ordered compare
//                   when the limit is not positive);
//                 * SetMaterialColourAndTexture() is skipped when the
//                   atomic, texture and computed RGBA are unchanged.
//               Draw order, random-number consumption and the rendered
//               result are unchanged; this is state-churn reduction, not a
//               different draw method (the SM2-level pipeline has no D3D9
//               instancing).
//               A true one-draw batch is not done here on purpose: the plant
//               atomics are drawn through RpAtomicRender, which runs the
//               grass render callback (shader/state setup in main.cpp), so
//               bypassing it with a hand-built vertex buffer would drop that
//               state setup.
//
// VEG-I6 (matrix stage, applied in CGrassRenderer::DrawTriPlants):
//   * terrain orientation - the plant basis is built once per TriPlant from
//     cross(V2-V1, V3-V1); degenerate triangles keep the identity basis and
//     the normal is flipped up so plants never grow downwards;
//   * per-plant wind phase from a position hash (no RNG consumption) and the
//     sheared Z row is renormalised to its pre-shear length, as CE's
//     _MainBending does (normalize(vNewPos)*fLength);
//   * player collision proxy - one sphere test per TriPlant against
//     FindPlayerPed(), then a vertical capsule push per plant (no RNG);
//   * 3-band LOD crossfade (LOD0 22-32, LOD1 15-25/40-55, LOD2 30-45/65-85 m,
//     scaled by m_farDist/60 and halved at medium quality) using a
//     position-hash dither in squared distance, replacing the single far band.

extern CGrassRenderer gGrassRenderer;
