#pragma once

// chars_ambient.h - shared ped ambient owner.
// Nesting-counted: only the outermost Enter writes pAmbient and only its
// Leave restores it. Called by the span contract (chars_contract.cpp) and by
// main.cpp's skin branch.
void chars_PedAmbientEnter(void);
void chars_PedAmbientLeave(void);
