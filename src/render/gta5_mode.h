#pragma once
// ============================================================
// GTA V dedicated pipeline mode (RAGE-9 lane).
//
// The GTA V look is selected at runtime through PIPELINE_GTA5 /
// config->gta5Mode and is currently a STUB: this module owns the
// mode flag + the pipeline dispatch entry point, while the concrete
// shader binds and renderer swaps come from the RAGE-3/4/5/7 lanes
// later. Until then GTA5 mode rides the PBR base pipes
// (BUILDING_PBR + CAR_MODERN + COLORFILTER_MODERN).
//
// GTA5_ApplyPipeline(Config*) is the single writer: readIniFile's
// pipeline switch and the debug-menu combo both call it so the flag
// and the enum can never disagree.
// ============================================================

struct Config;

// True when GTA V mode is selected (config->gta5Mode != 0).
bool GTA5_IsActive(void);

// Select GTA V mode: sets c->gta5Mode = 1, pins c->pipeline to
// PIPELINE_GTA5 and logs. Base pipes are left to the caller (the
// dispatch sets the PBR defaults); later lanes take them over.
void GTA5_ApplyPipeline(Config *c);

// Lifecycle stubs for the later RAGE lanes (shader/resource ownership).
// Idempotent, log-only today.
void GTA5_Init(void);
void GTA5_Shutdown(void);
