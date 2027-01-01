#pragma once
// ============================================================
// menu_internal.h - shared contract of the debug-menu family split.
//
// The menu lives in five TUs:
//   debugmenu_ui.cpp    core: ImGui init / WndProc / overlay / theme /
//                       DrawUnifiedDebugMenu + DrawMainPane orchestration
//   menu_settings.cpp   setting-row tables, kKeyDefaults, coverage groups
//   menu_rows.cpp       row descriptors, DrawRowControl, row drawing
//   menu_presets.cpp    PresetChoice helpers + reflection/radiosity/IV/
//                       water/GTA5 preset adapters
//   menu_sections.cpp   s_menuSections + tab/group panes
//
// Shared types are defined HERE (moved out of debugmenu_ui.cpp); shared
// statics stay DEFINED in the TU that owns them and every other TU sees
// them through the extern declarations below.
// ============================================================

// --- shared ImGui-free core (RowKind, RowGate, MenuRowEditKind, formatting,
// defaults, steps). menu_core.h carries no ImGui/Windows/D3D includes. -----
#include "menu_core.h"

// --- common includes of the family (moved from debugmenu_ui.cpp) ---------
#include "skygfx.h"
#include "imgui.h"
#include "imgui_impl_dx9.h"
#include "imgui_impl_win32.h"
#include "debugmenu_public.h"
#include "neo.h"
#include "debugmenu_theme.h"	// Aero/Bento palette + glass draw helpers
#include "modeManager.h"
#include "gta5_mode.h"	// RAGE-9: GTA V pipeline mode stub
#include <d3dx9.h>
#include <string.h>
#include <ctype.h>	// tolower - INI-key filter match
#include <string>
#include <vector>
#include <algorithm>

// --- shared types (moved from debugmenu_ui.cpp) --------------------------
// RowKind (and the RowGate bits) live in menu_core.h, included above.
struct SettingRow {
	const char *tab;	// tab this row lives on
	const char *grp;	// collapsing header inside that tab
	const char *key;	// exact INI key
	const char *label;	// UI label
	RowKind     kind;
	void       *ptr;	// NULL => no live variable
	float       lo, hi;
	const char *const *names;	// NULL-terminated (RK_ENUM)
	int         base;			// value of names[0]
	void      (*onEdit)(void);	// extra write-through after a change
	const char *note;			// tooltip extra
	unsigned    gate;			// RowGate bits, precomputed from key
	int         waterField;		// WaterProfileField index (waterPipe.h), -1 = none
	int         reflField;		// ReflectionField index (menu-local style fallback), -1 = none
};
// ============================================================
// PRESET CHOICE (generic virtual "Custom" combo entry)
//
// A combo driven by a named preset: selecting a preset stages its values,
// but the moment one of them diverges the combo flips to a virtual "Custom"
// entry that holds the user's edits. Switching presets never loses that set
// - selecting "Custom" restores it. Purely menu-local: nothing is persisted.
//
//   names/count : the real presets (names must also carry "Custom" at
//                 customIndex so the generic enum combo can draw it)
//   active      : current selection, 0..count-1 or customIndex
//   custom[]    : one saved value per preset field (12 slots; the IV grade
//                 preset tracks 9 of them)
// ============================================================
struct PresetChoice {
	const char *const *names;	// real preset names (plus the Custom entry)
	int count;					// number of real presets
	int customIndex;			// index of the virtual Custom entry (== count)
	int active;					// current selection
	float custom[12];		// saved custom values (IV grade uses 9)
	bool haveCustom;			// custom[] holds a snapshot
};
// One slot per reflection-model field the style profile pins.
enum ReflectionField {
	REFL_FIELD_ENV_INTENSITY = 0,	// vehEnvIntensity
	REFL_FIELD_STRENGTH_MODE,		// vehEnvStrengthMode
	REFL_FIELD_ENV_POWER,			// envPower
	REFL_FIELD_ENV_FRESNEL,			// envFresnel
	REFL_FIELD_IBL_AMBIENT,			// pbrIblAmbientWeight
	REFL_FIELD_CHROME_THRESH,		// vehChromeEnvThreshold
	REFL_FIELD_COUNT
};
// ============================================================
// IV GRADE PRESET CHOICE (PresetChoice user #4)
//
// The IV grade knobs on the GTA IV tab are one editable set: the grade
// sliders AND the per-stage Config::ivGradeMask bits (postfx.cpp DrawIVGrade
// gates each stage on its bit; all stages on = today's look). The combo
// stages the whole set:
//   IV Full       = every stage on (the IV-mode defaults, kKeyDefaults) -
//                   mask 0x7F;
//   IV Grade-only = the colour-grade bits only - exposure, desaturation,
//                   gamma - vignette and bloom off (mask 0x07);
//   IV Off        = neutral grade (no desaturation/saturation/curves/
//                   vignette/bloom, gamma and exposure 1) - mask 0.
// The virtual Custom entry keeps the divergent set - same contract as the
// radiosity/reflection/water/IV subsystem combos - including the user's mask
// (s_ivGradeCustomMask). Any bit edit flips the combo to Custom.
// ============================================================

// Stage bits of Config::ivGradeMask - the numbering postfx.cpp's IV grade
// stage map uses: bit0 exposure, bit1 desaturation, bit2 gamma, bit3
// vignette (intensity+radius+contrast), bit4 bloom; bit5 saturation and
// bit6 curves are reserved (no shader stage consumes them).
enum IvGradeMaskBit {
	IVGMB_EXPOSURE     = 1 << 0,
	IVGMB_DESATURATION = 1 << 1,
	IVGMB_GAMMA        = 1 << 2,
	IVGMB_VIGNETTE     = 1 << 3,
	IVGMB_BLOOM        = 1 << 4,
	IVGMB_SATURATION   = 1 << 5,	// reserved: ivSaturation has no shader stage
	IVGMB_CURVES       = 1 << 6,	// reserved: ivCurves has no shader stage
	IVGMB_ALL          = 0x7F
};
// ============================================================
// SECTION REGISTRY — the master-detail navigation model.
//
// The old layout was a two-level tab hierarchy: nine top-level tabs, and
// inside "Main" a fourteen-tab strip with FittingPolicyScroll that
// side-scrolled whenever the window was narrower than the strip. Both
// levels are folded into ONE master-detail pair:
//
//   LEFT  : the section list below, grouped by category, every effect
//           with a master switch carrying a colour-coded ON/OFF pill.
//           Arrow keys move nav focus, Enter opens (ImGui nav + Selectable).
//   RIGHT : the active section's pane - either its SettingRow rows
//           (DrawRowsForTab) or a custom body (drawFn).
//
// The top tab strip is gone: every former top-level tab is a section here,
// so nothing is reachable only through a scrolling strip and each section
// is exactly one click (or two arrow presses) from any other.
// ============================================================
enum MenuCategory {
	MC_GENERAL = 0,		// Overview (pipeline, masters, presets)
	MC_GRAPHICS,		// every visual section + Advanced (one pane)
	MC__COUNT
};
struct MenuSection {
	const char *id;		// SettingRow::tab id carrying this section's rows
	const char *label;	// nav + pane title
	MenuCategory cat;
	const char *desc;	// one-liner under the pane title / nav tooltip
	int         sw;		// EffectSwitch, or -1 when there is no on/off switch
	void      (*drawFn)(void);	// NULL = generic pane (rows for `id`)
};

// --- C-linkage diagnostics surface (declared in debugmenu_ui.cpp) --------
extern "C" {
	void PfNote(const char *fmt, ...);
	int  PfSnapshotNames(const char **names, float *cpuMs, float *cpuMin, float *cpuAvg,
	                     float *cpuMax, float *gpuMs, int max);
	void PfFrameInfo(float *ms, float *mn, float *avg, float *mx,
	                 long long *draws, long long *verts, long long *tris,
	                 int *psBinds, int *vsBinds);
	const float *PfFrameHistory(int *count);
	int  PfBindSnapshot(const char **tags, void **lastPS, void **lastVS,
	                    int *ps, int *vs, int max);
	int  PfNotesSnapshot(char *out, int outSize);
	void PfResetStats(void);
}

// --- shared helpers and statics ------------------------------------------
// defined in src/core/menu_presets.cpp
void ApplyPipelineFromMenu(void);
// defined in src/core/menu_presets.cpp
void ApplyPipelineOverrideFromMenu(void);
// defined in src/core/menu_sections.cpp
void ClampMenuRanges(void);
// defined in src/core/menu_sections.cpp
// A12 (ch 83 step 1): non-ImGui wrapper over EffectSwitchOn (declaration only).
bool MenuSectionEffectSwitchOn(int sw);
// defined in src/core/debugmenu_ui.cpp
std::string CurrentIniPathString(void);
// defined in src/core/menu_sections.cpp
void DrawEffectiveSummary(void);
// defined in src/core/debugmenu_ui.cpp
void DrawMainPane(void);
// defined in src/core/menu_rows.cpp
bool DrawRowsForTab(const char *tab, const char *filter, bool compact = false);
// defined in src/core/menu_rows.cpp
bool DrawRowsFrom(const std::vector<SettingRow> &rows, const char *tab, const char *filter, bool compact = false);
// defined in src/core/menu_sections.cpp
void DrawSectionNav(void);
// defined in src/core/menu_sections.cpp
void DrawSectionPane(const MenuSection &s);
// --- GTA VI 7-tab ImGui view map (view layer only; s_menuSections frozen) --
// defined in src/core/menu_sections.cpp
int  ImGuiMenu_TabCount(void);
const char *ImGuiMenu_TabName(int tab);
void ImGuiMenu_DrawTabs(void);
void ImGuiMenu_DrawActivePane(void);
// U6: cycle the active ImGui tab (delta +/-1, wraps, skips empty members).
void ImGuiMenu_TabCycle(int delta);
int  ImGuiMenu_FindSection(const char *id);
bool ImGuiMenu_IsToolId(const char *id);
// tool pane bodies (defined in src/core/debugmenu_ui.cpp)
void ImGuiTool_DrawPresets(void);
void ImGuiTool_DrawCustomConfigs(void);
void ImGuiTool_DrawResetDefaults(void);
void ImGuiTool_DrawModifiedSettings(void);
void ImGuiTool_DrawSystemTools(void);
// tool pane bodies (defined in src/core/menu_sections.cpp)
void ImGuiTool_DrawInfo(void);
void ImGuiTool_DrawDiagnostics(void);
// controlled INI save button (defined in src/core/menu_settings.cpp)
void ImGuiMenu_DrawSaveButton(void);

// Shared globals used by menu save path (defined in main.cpp / debugmenu_ui.cpp).
extern char asipath[];
extern int currentConfig;
extern int numConfigs;
extern void IniPathForSlot(int slot, char *out, int outSize);
// defined in src/core/menu_rows.cpp
bool DrawSettingRow(const SettingRow &r);
// defined in src/core/menu_rows.cpp
// UI-look row visibility gate (permissive; UI Settings rows always visible);
// thin wrapper over MenuCore_RowHiddenBySkinGate, shared with the native page.
bool RowHiddenByUiSkinGate(const SettingRow &r);
// defined in src/core/menu_presets.cpp
void EnvMapSizeRowEdit(void);
// defined in src/core/menu_rows.cpp
bool FinishRowEdit(const SettingRow &r, bool changed);
// defined in src/core/debugmenu_ui.cpp
void ForwardPlus_StatsText(char *out, int outSize);
// defined in src/core/menu_settings.cpp
std::vector<SettingRow> & GetCoverageRows(void);
// defined in src/core/menu_settings.cpp
std::vector<SettingRow> & GetSettingRows(void);
// defined in src/core/menu_presets.cpp
void Gta5ModeRowEdit(void);
// defined in src/core/menu_presets.cpp
void IvGradeMaskRowEdit(void);
// defined in src/core/menu_presets.cpp
void IvGradeMaskSet(int bit, bool on);
// defined in src/core/menu_presets.cpp
void IvGradePresetRowEdit(void);
// defined in src/core/menu_presets.cpp
void IvGradePresetSyncChoice(void);
// defined in src/core/menu_sections.cpp
void MenuWriteMissingIniKeys(const char *path);
// defined in src/core/menu_presets.cpp
void MsaaLevelRowEdit(void);
// defined in src/core/menu_presets.cpp
const char * PresetChoiceName(const PresetChoice &pc, int idx);
// defined in src/core/menu_presets.cpp
void RadiosityFieldRowEdited(void);
// defined in src/core/menu_presets.cpp
void RadiositySyncChoice(void);
// defined in src/core/menu_presets.cpp
void RadiosityTypeRowEdit(void);
// defined in src/core/debugmenu_ui.cpp
int ReadCurrentIniInt(const char *key, int def);
// defined in src/core/menu_presets.cpp
bool ReflectionFieldOverridden(ReflectionField f);
// defined in src/core/menu_presets.cpp
bool ReflectionFieldReset(ReflectionField f);
// defined in src/core/menu_presets.cpp
void ReflectionFieldRowEdited(ReflectionField f);
// defined in src/core/menu_presets.cpp
void ReflectionStyleRowEdit(void);
// defined in src/core/menu_presets.cpp
void ReflectionStyleSyncChoice(void);
// defined in src/core/menu_settings.cpp
bool ResetRowToDefault(const SettingRow &r);
// defined in src/core/menu_settings.cpp
void RowDefaultStr(const SettingRow &r, float d, char *buf, int n);
// defined in src/core/menu_settings.cpp
bool RowDefaultValue(const SettingRow &r, float *out);
// defined in src/core/menu_settings.cpp
bool RowHardOverride(const SettingRow &r, char *eff, int effSize, const char **why);
// defined in src/core/menu_settings.cpp
const char * RowInactiveReason(const SettingRow &r);
// defined in src/core/menu_rows.cpp
bool RowIsChanged(const SettingRow &r);
// defined in src/core/menu_settings.cpp
bool RowIsGrey(const SettingRow &r);
// defined in src/core/menu_rows.cpp
bool RowMatches(const SettingRow &r, const char *filter);
// defined in src/core/menu_settings.cpp
void RowResetPopup(const SettingRow &r);
// defined in src/core/menu_settings.cpp
const char * RowSection(const SettingRow &r);
// defined in src/core/menu_settings.cpp
void RowValueStr(const SettingRow &r, char *buf, int n);
// defined in src/core/menu_settings.cpp
const char * RowWarnReason(const SettingRow &r);
// defined in src/core/debugmenu_ui.cpp
extern void TreeAlpha_SetProfile(int fx);
// defined in src/core/menu_presets.cpp
void WaterPresetRowEdit(void);
// defined in src/core/menu_presets.cpp
void WaterPresetSyncChoice(void);
// defined in src/core/debugmenu_ui.cpp
void cfEnableRowIntent(void);
// defined in src/core/debugmenu_ui.cpp
// cloudRenderFix removed (cloud-system unification: baked in)
// defined in src/core/debugmenu_ui.cpp
void diagLevelRowEdit(void);
// defined in src/core/debugmenu_ui.cpp
extern int explicitBuildingPipe_tmp;
// defined in src/core/debugmenu_ui.cpp
extern int transparentLockon, fixShadows, fixShadowDecalBias, fixShadowNearPlane;
// defined in src/core/debugmenu_ui.cpp
extern bool disableClouds, disableGamma, fixPcCarLight, privateHooks, forceWindShader;
// defined in src/core/debugmenu_ui.cpp
extern int g_fpGpuLightCount;
// defined in src/core/debugmenu_ui.cpp
extern int g_fpNumLights;
// defined in src/core/debugmenu_ui.cpp
extern IDirect3DTexture9 *g_iblTex;
// defined in src/core/debugmenu_ui.cpp
extern int g_pfEnable;
// defined in src/core/debugmenu_ui.cpp
extern int g_pfGpuTimers;
// defined in src/core/debugmenu_ui.cpp
extern int g_waterFresnelSplit;
// defined in src/core/debugmenu_ui.cpp
extern bool g_waterParallaxActive;
// defined in src/core/debugmenu_ui.cpp
extern bool iCanHasNeoDrops;
// defined in src/core/debugmenu_ui.cpp
extern bool iCanHasSunGlare;
// defined in src/core/menu_sections.cpp
extern const int kSectionCount;
// defined in src/core/debugmenu_ui.cpp
extern int menuGetNoiseQuality(void);
// defined in src/core/debugmenu_ui.cpp
extern void menuSetNoiseQuality(int q);
// defined in src/core/debugmenu_ui.cpp
void profilerEnableRowEdit(void);
// defined in src/core/debugmenu_ui.cpp
void profilerGpuRowEdit(void);
// defined in src/core/menu_sections.cpp
extern int s_activeSection;
// defined in src/core/menu_settings.cpp
extern const char *const s_buildNames[];
// defined in src/core/menu_settings.cpp
extern const char *const s_cfNames[];
// defined in src/core/debugmenu_ui.cpp
extern bool s_filterChanged;
// defined in src/core/menu_presets.cpp
extern PresetChoice s_ivGradeChoice;
// defined in src/core/menu_presets.cpp
extern const char *const s_ivGradePresetNames[];
// defined in src/core/menu_sections.cpp
extern const MenuSection s_menuSections[];
// defined in src/core/menu_settings.cpp
extern const char *const s_noise[];
// defined in src/core/debugmenu_ui.cpp
extern bool s_ovEnabled;
// defined in src/core/menu_settings.cpp
extern const char *const s_pipeNames[];
// defined in src/core/menu_presets.cpp
extern PresetChoice s_radChoice;
// defined in src/core/menu_presets.cpp
extern const char *const s_radTypeNames[];
// defined in src/core/menu_presets.cpp
extern PresetChoice s_reflChoice;
// defined in src/core/menu_presets.cpp
extern const char *const s_reflStyleNames[];
// defined in src/core/debugmenu_ui.cpp
extern char s_settingFilter[96];
// defined in src/core/menu_presets.cpp
extern int s_vanillaMode;
// defined in src/core/menu_settings.cpp
extern const char *const s_vehNames[];
// defined in src/core/menu_presets.cpp
extern PresetChoice s_waterChoice;
// defined in src/core/menu_presets.cpp
extern const char *const s_waterPresetNames[];
// defined in src/core/menu_settings.cpp
extern const char *const s_waterSty[];
// defined in src/core/menu_presets.cpp
void treeFxRowEdit(void);
// defined in src/core/menu_presets.cpp
void vanillaModeRowEdit(void);

