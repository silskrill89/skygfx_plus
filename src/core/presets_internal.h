#pragma once

#include "skygfx.h"

// Internal to the preset subsystem. Applies the complete vanilla baseline
// (every visual toggle reset to stock-game values) used by the Vanilla and
// Vanilla+QoL presets; qol additionally enables the PC quality-of-life fixes.
// Defined in presets_vanilla.cpp, called from ApplyPreset in presets.cpp.
void ApplyVanillaBaseline(Config *c, bool qol);
