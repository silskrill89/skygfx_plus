#pragma once
// ============================================================
// menu_core.h - shared, ImGui-free row semantics for the debug-menu family.
//
// NO ImGui / Windows / D3D includes. Included by menu_internal.h (ImGui
// family), menu_native.h (native bridge ABI) and menu_core.cpp. Owns:
//   * RowKind (12 kinds, values unchanged from menu_internal.h)
//   * RowGate bits (24 gates, moved from menu_settings.cpp)
//   * MenuRowEditKind (semantic edit kind shared by core + native bridge)
//   * pure predicates: grey kind set, edit kind, gate ownership, hard override
//   * value formatting: ImGui string, native string, reset-default string
//   * default table lookup (kKeyDefaults moved from menu_settings.cpp)
//   * edit step tables + range fallbacks (moved from menu_native.cpp)
//
// Struct layouts (SettingRow, PresetChoice, ...) stay in menu_internal.h so
// menu_native.cpp never sees ImGui headers. Core functions take the row
// fields they need explicitly; callers pass NULL/0 defaults on missing data.
// No allocation, no Config writes, no logging, no SEH here (callers fence).
// ============================================================

// --- row kinds (moved from menu_internal.h; values unchanged) ------------
enum RowKind {
	RK_BOOL,		// int-sized bool (RwBool / int 0|1) -> checkbox
	RK_BOOL8,		// 1-byte bool -> checkbox
	RK_INT,			// int -> slider
	RK_FLOAT,		// float -> slider
	RK_ENUM,		// int -> combo, value = base + index
	RK_STATIC,		// int shown GREYED (no live edit path)
	RK_STATICB,		// bool shown GREYED
	RK_STATICF,		// float shown GREYED (stored + saved, but no consumer)
	RK_NONE,		// no variable at all -> GREYED
	RK_NOISEQ,		// [General] NoiseQuality -> main.cpp accessors
	RK_MASK,		// one bit of an int bitmask (ptr = mask, base = bit) -> checkbox
	RK_INIINT		// startup-only int read from the current INI (no live variable)
};

// --- per-row inactive gate bits (moved from menu_settings.cpp) ------------
// Precomputed once per row-list rebuild from the INI key (RowGatesFor). A
// bitmask, not a single enum: a key can belong to more than one gate
// (normalMapIntensity is both plugin- and enable-gated) and RowInactiveReason
// reports reasons in its original chain order.
enum RowGate : unsigned {
	RG_NONE        = 0,
	RG_COLORFILTER = 1u << 0,	// colorFilter while colorFilterEnable=0
	RG_WATER_TC    = 1u << 1,	// water shallow/deep colours while waterUseTimecycle=1
	RG_PIPECHAIN   = 1u << 2,	// pipe-chain detail while pipeChainEnable=0
	RG_NORMMAP_PLG = 1u << 3,	// normal-map rows without the RW plugin
	RG_NORMMAP_ON  = 1u << 4,	// normal-map detail while normalMapEnable=0
	RG_SUNGLARE    = 1u << 5,	// sunGlare without the game's sun-glare hook
	RG_NEODROPS    = 1u << 6,	// neoWaterDrops without the neo drops
	RG_FP_DEBUG    = 1u << 7,	// forwardPlusDebug while Forward+ is off
	RG_TONEMAP     = 1u << 8,	// exposure knobs while auto-exposure is off
	RG_IVGRADE     = 1u << 9,	// IV grade knobs while the grade is off (ivGradeEnable=0)
	RG_MOTIONBLUR  = 1u << 10,	// motion-blur knobs while the pass is off
	RG_BLOOM       = 1u << 11,	// bloom knobs while bloomEnable=0
	RG_SUNSHAFTS   = 1u << 12,	// sun-shaft knobs while sunShaftsEnable=0
	RG_DOF         = 1u << 13,	// DoF knobs while dofEnable=0
	RG_GODRAYS     = 1u << 14,	// god-ray knobs while godRaysEnable=0
	RG_HEIGHTFOG   = 1u << 15,	// height-fog knobs while heightFogEnable=0
	RG_SSSPOST     = 1u << 16,	// SSS post blur knobs while sssPostProcessEnable=0
	RG_SKIN        = 1u << 17,	// skin knobs while skinEnhanceEnable=0
	RG_TRAILS      = 1u << 18,	// trail knobs while vcsTrails=0
	RG_GRAIN       = 1u << 19,	// grainIntensity while grainEnable=0
	RG_TEXALPHA    = 1u << 20,	// texAlphaClassify outside its two consumers
	RG_WATER_PLX   = 1u << 21,	// custom-water knobs while waterParallaxEnable=0
	RG_EFFECTS_FX  = 1u << 22,	// [Effects] stack detail while effectsEnable=0
	RG_SHADOW_OFF  = 1u << 23	// [Shadows] detail while shadowMode=0 (Off)
};

// --- semantic edit kind for registry rows (native bridge ABI + core) ------
// Replaces the old per-native NativeRowEditKind mirror (menu_native.h). The
// bridge returns these values; unknown/new kinds degrade to MERK_READ_ONLY.
enum MenuRowEditKind {
	MERK_READ_ONLY = 0,
	MERK_BOOL,
	MERK_BOOL8,
	MERK_INT,
	MERK_FLOAT,
	MERK_ENUM,
	MERK_MASK,
	MERK_NOISEQ,
	MERK_COUNT
};

// Published counts for the one-shot `[NativeMenu] core init` receipt.
enum {
	MENUCORE_KIND_COUNT          = 12,	// RowKind values (RK_BOOL..RK_INIINT)
	MENUCORE_GATE_COUNT          = 24,	// RowGate bits (RG_COLORFILTER..RG_SHADOW_OFF)
	MENUCORE_STEP_OVERRIDE_COUNT = 21	// 11 float + 10 int per-key steps
};

// Forward declaration only: callers pass the live Config pointer; the core
// TU includes skygfx.h for the layout. Keeps this header free of Windows/D3D.
struct Config;

// Per-row reset default entry (moved from menu_settings.cpp kKeyDefaults).
struct KeyDefault { const char *key; float value; };

// --- pure predicates ------------------------------------------------------
// Grey/read-only kind set: RK_STATIC, RK_STATICB, RK_STATICF, RK_NONE, RK_INIINT.
bool            MenuCore_RowIsGrey(RowKind kind);
// RowIsGrey || (kind != RK_NOISEQ && ptr == NULL) -> MERK_READ_ONLY; else kind map.
MenuRowEditKind MenuCore_RowEditKind(RowKind kind, const void *ptr);
// Key -> RowGate bitmask (exact key lists moved from menu_settings.cpp).
unsigned        MenuCore_RowGatesFor(const char *key);
// Config-param hard runtime override predicate (PBR -> Modern colour filter).
// Clears *eff/*why on entry; preserves the exact colourFilter/PBR reason text.
// Returns true and fills eff ("Modern (8)") + why when overridden.
bool            MenuCore_HardOverride(unsigned gate, const struct Config *cfg,
                                      char *eff, int effSize, const char **why);

// --- value formatting (caller provides the buffer; bounded snprintf) ------
// NULL-terminated enum name lookup, NULL when names/i out of range.
const char     *MenuCore_EnumNameAt(const char *const *names, int i);
// ImGui display value: reproduces menu_settings.cpp RowValueStr byte-for-byte.
// (kind, key, ptr, names, base match SettingRow fields.)
void            MenuCore_FormatImGui(RowKind kind, const char *key, const void *ptr,
                                     const char *const *names, int base,
                                     char *buf, int n);
// Native display value: BOOL/BOOL8/MASK -> ON/OFF, ENUM -> name only, other
// kinds match MenuCore_FormatImGui, and read-only rows get " [RO]" appended.
// outReadOnly (optional) receives true when the row is read-only.
void            MenuCore_FormatNative(RowKind kind, const char *key, const void *ptr,
                                      const char *const *names, int base,
                                      char *buf, int n, bool *outReadOnly);
// Reset-default display value: reproduces RowDefaultStr byte-for-byte.
void            MenuCore_FormatDefault(RowKind kind, const char *const *names, int base,
                                       float d, char *buf, int n);

// NULL-terminated string list membership (single copy of the helper the
// gate tables and menu_settings.cpp CoverageGroupIndex both need).
bool            MenuCore_KeyInList(const char *k, const char *const *list);

// Numeric row kinds a control can read/write through a live pointer
// (RK_BOOL/RK_BOOL8/RK_MASK/RK_INT/RK_FLOAT/RK_ENUM). One switch for
// menu_rows.cpp RowNeedsLivePtr and menu_settings.cpp RowModeValueWritable.
bool            MenuCore_RowIsNumericKind(RowKind kind);

// Startup-only INI keys (restart badge + preset restart query): the one
// 13-entry list, shared by menu_rows.cpp and the native bridge.
bool            MenuCore_RowNeedsRestart(const char *key);

// UI-look row visibility gate: permissive (UI Settings rows always visible;
// customSkinning 1=show UI look/skin option, 0=hidden was the old rule).
// Single predicate behind RowHiddenByUiSkinGate (ImGui) and the native
// page's skin gate. Unreachable-config divergence: with cfg == NULL this
// returns false, while the old native helper returned true; the native page
// only ever asks about registry rows and GetSettingRows() is empty when
// config is null, so no reachable path changes.
bool            MenuCore_RowHiddenBySkinGate(const char *key, const struct Config *cfg);

// --- defaults -------------------------------------------------------------
// Lookup the parser/fresh-install reset default for an INI key. No Config write.
bool            MenuCore_DefaultValue(const char *key, float *out);

// --- edit stepping --------------------------------------------------------
// Per-key step overrides + original range fallbacks. kind is MERK_FLOAT or
// MERK_INT; other kinds return 0. Return value cast to int for MERK_INT.
float           MenuCore_StepFor(MenuRowEditKind kind, const char *key, float lo, float hi);

// --- A13: named config name validator + hex hotkey policy (ch 84) ---------
// Canonical named-config validator (moved from debugmenu_ui.cpp:773-784):
// non-NULL, length 1..MENUCORE_CFG_NAME_BUF-1 (the overlay's s_cfgNameBuf is
// 64 bytes), not "."/"..", no path separators or Windows-illegal filename
// characters. Shared by the ImGui overlay and the native named-config page.
enum { MENUCORE_CFG_NAME_BUF = 64 };
bool            MenuCore_IsValidCfgName(const char *s);
// Hex hotkey keys (keySwitch/keyReload): native display is 0x%X, stepping is
// 1, and persistence stays the existing MenuWriteMissingIniKeys hex writer.
bool            MenuCore_RowIsHexKey(const char *key);

// --- M1: ONE shared navigation model (7 categories over s_menuSections[]) --
// Pure, bounds-checked, no allocation / logging / SEH. Section indices refer
// to s_menuSections[] in menu_sections.cpp; the ImGui 7-tab view and any
// future native navigation both derive their tab/section membership from
// here (single source of truth).
enum {
	MENUNAV_CATEGORY_COUNT = 7,	// DISPLAY..SYSTEM
	MENUNAV_SECTION_COUNT  = 31,	// s_menuSections[] indices 0..30
	MENUNAV_MAX_MEMBERS    = 16	// hard per-category member bound
};
// 7 categories in canonical order: DISPLAY, GRAPHICS, LIGHTING, WORLD,
// VEHICLES, CHARACTERS, SYSTEM.
int         MenuNav_CategoryCount(void);
// Canonical category name; NULL when cat is out of range.
const char *MenuNav_CategoryName(int cat);
// Number of s_menuSections[] members in cat; 0 when cat is out of range.
int         MenuNav_CategorySectionCount(int cat);
// s_menuSections[] index for member 0..count-1 of cat; -1 when invalid.
int         MenuNav_CategorySectionIndex(int cat, int member);
// Category owning a s_menuSections[] index; -1 when unknown.
int         MenuNav_FindCategoryOfSection(int sectionIdx);
// True iff every section 0..MENUNAV_SECTION_COUNT-1 appears in exactly one
// category, every member is in range, and no category exceeds
// MENUNAV_MAX_MEMBERS (or is empty).
bool        MenuNav_SelfCheck(void);
