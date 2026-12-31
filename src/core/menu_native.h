#pragma once

// Shared ImGui-free core (RowKind, RowGate, MenuRowEditKind, formatting,
// defaults, steps). Safe here: menu_core.h has no ImGui/Windows/D3D includes.
#include "menu_core.h"

// Native SA front-end menu integration entry point (menu_native.cpp).
void NativeMenu_Install(void);

// Semantic edit kinds for registry rows are the core enum (MenuRowEditKind,
// MERK_*), published by menu_core.h above. No native mirror/alias remains.
// NativeBridge_RowEditKind returns MenuRowEditKind values directly.

// C-linkage bridge over the settings registry (menu_internal.h). The native
// menu TU includes this header only; the bridge is the single owner of the
// SettingRow / MenuSection layout contract.
//
// Only entry points the native pages actually call are declared here: the
// A5/A7/A8/A9 row-options, info and diagnostics bridge surface built for the
// never-shipped native Info/Diagnostics pages was removed in the menu dedupe
// pass (see docs/reports/dedupe-menu.md); the ImGui side keeps the same data
// through menu_internal.h / menu_sections.cpp directly.
extern "C" {
int         NativeBridge_RowCount(void);
void*       NativeBridge_RowAt(int idx);
int         NativeBridge_RowEditKind(void* row);
const char* NativeBridge_RowTab(void* row);
const char* NativeBridge_RowKey(void* row);
const char* NativeBridge_RowLabel(void* row);
float       NativeBridge_RowLo(void* row);
float       NativeBridge_RowHi(void* row);
int         NativeBridge_RowBase(void* row);
int         NativeBridge_RowEnumCount(void* row);
int         NativeBridge_RowGetInt(void* row, int* out);
void        NativeBridge_RowSetInt(void* row, int v);
int         NativeBridge_RowGetFloat(void* row, float* out);
void        NativeBridge_RowSetFloat(void* row, float v);
// Core native presentation (ON/OFF, enum name-only, " [RO]"); returns 1 when
// the row is read-only. C ABI wrapper over MenuCore_FormatNative for A2.
int         NativeBridge_RowFormatNative(void* row, char* buf, int n);
void        NativeBridge_FinishRowEdit(void* row, int changed);
void        NativeBridge_MenuWriteMissingIniKeys(const char* path);
int         NativeBridge_MenuGetNoiseQuality(void);
void        NativeBridge_MenuSetNoiseQuality(int q);
int         NativeBridge_SectionCount(void);
const char* NativeBridge_SectionId(int idx);
const char* NativeBridge_SectionLabel(int idx);
// --- A12: section desc / ON-OFF state / row group (ch 83 step 1) ----------
// All index-bounded and NULL-safe; SwitchOn delegates to EffectSwitchOn via
// the non-ImGui wrapper in menu_sections.cpp (SEH-fenced, no config writes).
const char* NativeBridge_SectionDesc(int idx);
int         NativeBridge_SectionSw(int idx);
int         NativeBridge_SectionHasSwitch(int idx);
int         NativeBridge_SectionSwitchOn(int idx);
const char* NativeBridge_RowGroup(void* row);

// --- A9: bounded reason / gate / lock accessors (ch 80 step 1) --------
// All take a registry row handle (NULL-safe), validate the Config pointer and
// copy into the caller's buffer with an explicit NUL (out-size guarded, no
// heap). Text accessors return 1 when a non-empty string was copied, 0
// otherwise; predicate accessors return 0/1. Reason accessors are SEH-fenced
// in the bridge and never write Config. The full strings live here for the
// row-details page; NativeMenu draw only reads the boolean flags.
int         NativeBridge_RowInactiveReason(void* row, char* buf, int n);
int         NativeBridge_RowHardOverride(void* row, char* eff, int effN,
                                         char* why, int whyN);
int         NativeBridge_RowNeedsRestart(void* row);
int         NativeBridge_RowWaterOverride(void* row);
int         NativeBridge_RowReflectionOverride(void* row);
// A18 (ch 42): menu-side range guards (ClampMenuRanges: tonemap min<=max pin,
// curve bounds, SSAO/env/chrome clamps). NULL-config safe, SEH-fenced, no
// heap; called from the native edit path before FinishRowEdit/persist so the
// INI never holds tonemapMinExposure > tonemapMaxExposure.
void        NativeBridge_ClampMenuRanges(void);

// --- A5: per-row change state ---------------------------------------------
// RowIsChanged: current value differs from the parser default (RowIsChanged).
int         NativeBridge_RowIsChanged(void* row);

// --- A10: PresetChoice sync + onEdit shim audit (ch 81) -------------------
// NativeBridge_RowSyncChoice: dispatches by exact row key to the shared
// menu_presets.cpp sync helper (reflectionStyle -> ReflectionStyleSyncChoice,
// radiosityType -> RadiositySyncChoice, waterPreset -> WaterPresetSyncChoice,
// ivGradePreset -> IvGradePresetSyncChoice), SEH-fenced, emits
// `[NativeMenu] sync key=... active=... custom=0|1` on state change.
// NULL-safe; returns 1 when the row key is one of the four PresetChoice rows.
int         NativeBridge_RowSyncChoice(void* row);
// NativeBridge_RowEditShimName: copies the row's onEdit shim name (e.g.
// "IvGradeMaskRowEdit") into buf; out-size guarded, NUL-terminated, no heap.
// Returns 1 when the row carries a known shim, 0 otherwise (buf untouched
// apart from the NUL seed).
int         NativeBridge_RowEditShimName(void* row, char* buf, int n);

// --- A7: effective summary (menu_sections.cpp) ------------------------------
// Shared effective-summary text builder (menu_sections.cpp). Writes
// newline-separated lines identical to the ImGui DrawEffectiveSummary pane;
// returns the line count (0 on bad args). Null config writes "config
// unavailable". Bounded, NUL-terminated, no heap.
int         MenuBuildEffectiveSummary(char* out, int outSize);

// --- A6: changed-only enumeration (ch 77 step 2) ---------------------------
// Bounded walk of GetCoverageRows() (deduped by key: first occurrence wins,
// so the 40 duplicated keys / 85 rows from feature-parity.md:128-138 appear
// once), filtered by RowIsChanged (rows without a parser default count as
// changed). Writes up to cap registry row indices (GetSettingRows order)
// into outIdx, seeding unused entries to -1; returns the total changed-row
// count (walk capped 1024, out cap 512). SEH-fenced, null-safe, no heap.
// Runs only from page build (never from the draw hook).
int         NativeBridge_ChangedRows(int* outIdx, int cap);
// M2: Reset all settings - resets every changed resettable row across all
// sections through the same bounded walk (tabId NULL = all tabs), syncs
// PresetChoice combos; SEH-fenced, bounded, no heap. outChanged receives the
// count of rows actually reset; returns 1 when the walk completed.
int         NativeBridge_ResetAll(int* outChanged);

// --- A4: presets browser + apply (ch 75) ----------------------------------
// The preset tables (presetNames[]/presetConfigs[] in presets_table.cpp) stay
// owned by the preset subsystem; the native TU never indexes them directly.
// Every accessor is NULL/out-of-range guarded and SEH-fenced in the bridge.
int         NativeBridge_PresetCount(void);
const char* NativeBridge_PresetName(int idx);
// Fills human-readable summary strings (building/vehicle pipe + colour
// filter names via s_buildNames/s_vehNames/s_cfNames) and the grade/ssao/
// trails flags (0/1) for preset idx. Output buffers seeded empty; returns 1
// on success, 0 on bad index/fault.
int         NativeBridge_PresetSummary(int idx, char* building, int bN,
                                       char* vehicle, int vN, char* filter, int fN,
                                       int* grade, int* ssao, int* trails);
// Composes the ImGui apply sequence: ApplyPreset(config, idx);
// resetValues(); derivePipelineFromPipes(config) - SEH-fenced, null config or
// out-of-range index returns 0 without any write. Persist is the caller's job
// (only after confirm).
int         NativeBridge_PresetApply(int idx);

// --- A13: named custom configs (ch 84) -------------------------------------
// CfgListRefresh scans <asipath>configs\*.ini with FindFirstFileA into fixed
// static arrays (cap 32, names <= 63 chars; no heap), skips directories,
// requires a ".ini" suffix, strips it, validates every name with the shared
// MenuCore_IsValidCfgName (traversal/illegal chars rejected, skipped + logged
// once) and sorts A-Z. SEH-fenced, find handle always closed. Returns the
// stored entry count (0..32). Runs only from page build / actions.
int         NativeBridge_CfgListRefresh(void);
const char* NativeBridge_CfgNameAt(int idx);
// Canonical validator wrapper (MenuCore_IsValidCfgName), SEH-fenced.
int         NativeBridge_CfgNameIsValid(const char* name);
// Validates name, builds <asipath>configs\<name>.ini (MAX_PATH, bounded) and
// calls the shared loadConfigFile path (readIniFile + refreshIni). Returns 1
// on load ok, 0 on invalid name / null config / missing file / fault.
int         NativeBridge_CfgLoadNamed(const char* name);
}
