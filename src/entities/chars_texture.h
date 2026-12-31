#pragma once

#include "skygfx.h"

// chars_texture.h - stage-0 texture hand-back for the ped span.
// chars_PedStage0Resync itself stays declared in chars.h.

// Normalise stage 0 at span close (defined in chars_texture.cpp, called by
// chars_PedExitContract in chars_contract.cpp).
void chars_PedStage0HandBack(void);
