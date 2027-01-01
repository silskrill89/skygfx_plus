// weather.h — Weather/timecycle bridge (single timecyc source)
// Sits on top of the game's CTimeCycle: the engine's
// CTimeCycle::CalcColoursForPoint -> m_CurrentColours IS the source of truth
// for every timecycle colour (it reads whatever data\timecyc.dat sits in the
// game dir, vanilla or modded, and already applies the vanilla smog altitude
// blend). weather.cpp only restores the timecyc "Dir" column into
// Weather__Dir* (the column has no CColourSet slot) and runs the gated A1
// overcast sky lift.
//
// The exp-19 alt-timecyc test path (weathers2.dat set-2 overwrite of
// m_CurrentColours, hash/set selection, build-time blend) was removed - see
// docs/reports/atmosphere-unification.md.

#pragma once

// Initialize weather system (parses the game dir data\timecyc.dat for the
// Dir-column restore only; never overwrites the engine's colour set)
void Weather_Init(const char *gameDir);

// Called each frame after CTimeCycle::Update(), BEFORE rendering reads
// m_CurrentColours. Restores the Dir column + runs the overcast sky lift.
void Weather_Update(void);

// Apply sun config multipliers (corona, core, streaks) to m_CurrentColours.
// Called every frame from RenderScene_hook, AFTER CTimeCycle::Update() writes
// m_CurrentColours but BEFORE rendering reads it.
// Runs unconditionally — no weather blend checks.
void Weather_ApplySunConfig(void);
