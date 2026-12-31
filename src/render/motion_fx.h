#pragma once
// =============================================================================
// motion_fx.h - motion FX family (parent motion_fx.cpp, child wind math folded)
//
// Backport note (W7-5a): the reference checkout splits the family into
// motion_fx.cpp (PARENT - animation application + randomness/physics seams) and
// wind.cpp (CHILD - the pure wind field/gust/variation math). This lane's write
// scope named only treeWind.* and motion_fx.*, so the child math is folded into
// motion_fx.cpp with its Wind_ClockMs / Wind_ComputeLean seams preserved as
// local functions. No header for the child, same as the reference.
//
// ONE MOTION CLOCK: MotionFxClockSeconds() below is the ONLY clock engine in
// the family (wind's game-ms accumulator, exported in the seconds domain).
// It is deliberately NOT a QPC wall clock like SoftbodyWaterClockSeconds():
// the CTimer__ms_fTimeStep accumulator is pause-safe by construction (the step
// reads 0 while paused, so sway freezes with the game), and the wind phase
// tables are defined in game-ms ticks (4096 ms period, 2^24 ms phase-invisible
// wrap), so re-expressing them in QPC seconds would be a math rewrite for zero
// behavioural gain. One clock per family, one exported accessor.
//
// FAMILY COUPLING (documented seams, no duplicated state):
//   * randomness: DROPPED in this checkout - the reference applies a
//     per-material gust-amplitude band from NoiseMaterialVariation(noise.h),
//     which our SkyNoise does not provide (noise.h here is the cloud tile
//     service). motion_fx.cpp documents the drop; motionFx_lean is a thin
//     wrapper over the pure child math until a noise-lane generator exists.
//   * physics (softbody / water_swell): wind is strictly READ-ONLY -
//     it consumes no SoftbodyWaterClockSeconds and no WaterSwell::Height and
//     writes nothing back, so a gust can never desync the water clock.
// =============================================================================

// The ONE motion-family clock: game-ms accumulated once per RW render frame
// (pause-safe), as seconds.
extern float MotionFxClockSeconds(void);
