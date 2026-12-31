#include "menu_internal.h"
#include "menu_native.h"
#include <string.h>

// A4 (ch 75 step 3): pipe-conjunction fix #4 helper from main_config.cpp.
// Declared the same way debugmenu_ui.cpp:59 does (not in a shared header).
extern void derivePipelineFromPipes(Config *c);

// U3 (UI look preset row): defined in menu_settings.cpp.
extern int s_uiPresetIndex;
void UiPresetSyncFromConfig(void);

// A13 (ch 84): game directory with trailing '\' (defined in main.cpp; the
// overlay declares it the same way, debugmenu_ui.cpp:46).
extern char asipath[MAX_PATH];

// Bridge for menu_native.cpp: the only TU that touches menu_internal.h types
// on behalf of the native menu. Rows are addressed by index so a registry
// rebuild (config slot switch) can never leave a dangling SettingRow* in the
// page model; every accessor validates the pointer and the live field kind.

extern "C" {

static const SettingRow* AsRow(void* row)
{
	return row ? (const SettingRow*)row : NULL;
}

// Bounded copy, defined below; forward-declared for the A10 shim-name lookup.
static int CopyBounded(char* dst, int n, const char* src);

int NativeBridge_RowCount(void)
{
	// A15 (ch 86 / ch 94): SEH-fenced registry size read. -1 = fault, so the
	// page token compare treats it as "no signal" instead of rebuilding.
	int n = -1;
	__try {
		n = (int)GetSettingRows().size();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		n = -1;
	}
	return n;
}

void* NativeBridge_RowAt(int idx)
{
	void* out = NULL;
	if(idx < 0)
		return NULL;
	__try {
		std::vector<SettingRow>& rows = GetSettingRows();
		if((size_t)idx < rows.size())
			out = (void*)&rows[(size_t)idx];
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		out = NULL;
	}
	return out;
}

int NativeBridge_RowEditKind(void* row)
{
	const SettingRow* r = AsRow(row);
	if(!r)
		return MERK_READ_ONLY;
	return (int)MenuCore_RowEditKind(r->kind, r->ptr);
}

const char* NativeBridge_RowTab(void* row)
{
	const SettingRow* r = AsRow(row);
	return r ? r->tab : NULL;
}

const char* NativeBridge_RowKey(void* row)
{
	const SettingRow* r = AsRow(row);
	return r ? r->key : NULL;
}

const char* NativeBridge_RowLabel(void* row)
{
	const SettingRow* r = AsRow(row);
	return r ? r->label : NULL;
}

float NativeBridge_RowLo(void* row)
{
	const SettingRow* r = AsRow(row);
	return r ? r->lo : 0.0f;
}

float NativeBridge_RowHi(void* row)
{
	const SettingRow* r = AsRow(row);
	return r ? r->hi : 0.0f;
}

int NativeBridge_RowBase(void* row)
{
	const SettingRow* r = AsRow(row);
	return r ? r->base : 0;
}

int NativeBridge_RowEnumCount(void* row)
{
	const SettingRow* r = AsRow(row);
	if(!r || !r->names)
		return 0;
	int n = 0;
	while(n < 64 && r->names[n])
		n++;
	return n;
}

int NativeBridge_RowGetInt(void* row, int* out)
{
	const SettingRow* r = AsRow(row);
	if(!r || !r->ptr || !out)
		return 0;
	switch(r->kind){
	case RK_BOOL:  *out = *(int*)r->ptr ? 1 : 0; return 1;
	case RK_BOOL8: *out = *(bool*)r->ptr ? 1 : 0; return 1;
	case RK_MASK:  *out = ((*(int*)r->ptr) & r->base) ? 1 : 0; return 1;
	case RK_INT:
	case RK_ENUM:  *out = *(int*)r->ptr; return 1;
	default:       return 0;
	}
}

void NativeBridge_RowSetInt(void* row, int v)
{
	const SettingRow* r = AsRow(row);
	if(!r || !r->ptr)
		return;
	switch(r->kind){
	case RK_BOOL:  *(int*)r->ptr = v ? 1 : 0; break;
	case RK_BOOL8: *(bool*)r->ptr = v != 0; break;
	case RK_MASK: {
		// A10 (ch 81 step 3): generic bit read-modify-write on the bound
		// mask; FinishRowEdit then runs r->onEdit (IvGradeMaskRowEdit) so
		// the IV grade preset flips to Custom exactly as ImGui does.
		// A18 (ch 45 hardening): the IV grade mask (Config::ivGradeMask) is
		// always written through IvGradeMaskSet, never via raw bit ops.
		if(config && r->ptr == (void*)&config->ivGradeMask){
			__try { IvGradeMaskSet(r->base, v != 0); }
			__except(EXCEPTION_EXECUTE_HANDLER) {}
			break;
		}
		int* m = (int*)r->ptr;
		if(v)
			*m |= r->base;
		else
			*m &= ~r->base;
		break;
	}
	case RK_INT:
	case RK_ENUM:  *(int*)r->ptr = v; break;
	default:       break;
	}
}

int NativeBridge_RowGetFloat(void* row, float* out)
{
	const SettingRow* r = AsRow(row);
	if(!r || !r->ptr || !out || r->kind != RK_FLOAT)
		return 0;
	*out = *(float*)r->ptr;
	return 1;
}

void NativeBridge_RowSetFloat(void* row, float v)
{
	const SettingRow* r = AsRow(row);
	if(!r || !r->ptr || r->kind != RK_FLOAT)
		return;
	*(float*)r->ptr = v;
}

int NativeBridge_RowFormatNative(void* row, char* buf, int n)
{
	const SettingRow* r = AsRow(row);
	if(!r || !buf || n <= 0)
		return 0;
	if(r->kind == RK_NOISEQ){
		// A10 (ch 81 step 4): NOISEQ shows the s_noise tile name exactly like
		// ImGui (menu_rows.cpp:117-140); q >= 3 all map to the 1024 px tile.
		int q = 0;
		__try { q = menuGetNoiseQuality(); } __except(EXCEPTION_EXECUTE_HANDLER) { q = -1; }
		int shown = (q >= 0 && q <= 3) ? q : (q > 3 ? 3 : -1);
		buf[0] = '\0';
		if(shown >= 0 && s_noise[shown])
			snprintf(buf, (size_t)n, "%s", s_noise[shown]);
		else
			snprintf(buf, (size_t)n, "invalid (q=%d)", q);
		buf[n - 1] = '\0';
		return 0;
	}
	bool ro = false;
	MenuCore_FormatNative(r->kind, r->key, r->ptr, r->names, r->base, buf, n, &ro);
	return ro ? 1 : 0;
}

// ---- A10: PresetChoice sync dispatcher + shim-name lookup ----------------
// Four PresetChoice rows live in menu_presets.cpp (menu-local state; active
// is the row's own ptr). Bounded slot table, no heap, no pointers kept past
// the call: tracks the last emitted active/custom state for the change-only
// `[NativeMenu] sync` receipt (ch 93).
struct BridgeSyncSlot { int lastActive; int lastCustom; };
static BridgeSyncSlot s_syncSlots[4] = { { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 } };
static const char* const s_syncKeys[4] = {
	"reflectionStyle", "radiosityType", "waterPreset", "ivGradePreset"
};

// Run one shared sync helper and emit the change-only receipt. SEH-fenced:
// the sync helpers and the choice reads never escape a fault into the menu.
static void BridgeSyncOne(int slot)
{
	if(slot < 0 || slot > 3)
		return;
	int active = -1;
	int custom = -1;
	__try {
		switch(slot){
		case 0: ReflectionStyleSyncChoice(); active = s_reflChoice.active; custom = s_reflChoice.customIndex; break;
		case 1: RadiositySyncChoice();       active = s_radChoice.active;  custom = s_radChoice.customIndex;  break;
		case 2: WaterPresetSyncChoice();     active = s_waterChoice.active; custom = s_waterChoice.customIndex; break;
		case 3: IvGradePresetSyncChoice();   active = s_ivGradeChoice.active; custom = s_ivGradeChoice.customIndex; break;
		default: return;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return;
	}
	if(custom < 0)
		return;
	if(active < 0 || active > custom)
		return; // uninitialised/out-of-range choice: leave receipt alone
	const int isCustom = (active == custom) ? 1 : 0;
	if(s_syncSlots[slot].lastActive != active || s_syncSlots[slot].lastCustom != isCustom){
		s_syncSlots[slot].lastActive = active;
		s_syncSlots[slot].lastCustom = isCustom;
		dbglog("[NativeMenu] sync key=%s active=%d custom=%d",
			s_syncKeys[slot], active, isCustom);
	}
}

// Keep all four combos in step (called after any edit's onEdit hook, since a
// mask/field edit flips its combo to Custom inside onEdit).
static void BridgeSyncAll(void)
{
	if(!config)
		return;
	for(int i = 0; i < 4; i++)
		BridgeSyncOne(i);
}

int NativeBridge_RowSyncChoice(void* row)
{
	const SettingRow* r = AsRow(row);
	if(!r || !r->key || !config)
		return 0;
	__try {
		if(r->key && strcmp(r->key, "ui_preset") == 0){
			UiPresetSyncFromConfig();
			return (s_uiPresetIndex != 0) ? 1 : 0;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
	int slot = -1;
	__try {
		for(int i = 0; i < 4; i++){
			if(strcmp(r->key, s_syncKeys[i]) == 0){ slot = i; break; }
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
	if(slot < 0)
		return 0;
	BridgeSyncOne(slot);
	return 1;
}

void NativeBridge_FinishRowEdit(void* row, int changed)
{
	const SettingRow* r = AsRow(row);
	if(!r)
		return;
	FinishRowEdit(*r, changed != 0);
	if(changed)
		BridgeSyncAll();	// A10: receipt + state after onEdit flips
}

void NativeBridge_MenuWriteMissingIniKeys(const char* path)
{
	if(path)
		MenuWriteMissingIniKeys(path);
}

int NativeBridge_MenuGetNoiseQuality(void)
{
	return menuGetNoiseQuality();
}

void NativeBridge_MenuSetNoiseQuality(int q)
{
	menuSetNoiseQuality(q);
}

int NativeBridge_SectionCount(void)
{
	return kSectionCount;
}

const char* NativeBridge_SectionId(int idx)
{
	if(idx < 0 || idx >= kSectionCount)
		return NULL;
	return s_menuSections[idx].id;
}

const char* NativeBridge_SectionLabel(int idx)
{
	if(idx < 0 || idx >= kSectionCount)
		return NULL;
	return s_menuSections[idx].label;
}

// --- A12 (ch 83 step 1): section desc / switch readout / row group --------
// Read-only, index-clamped, NULL-safe; SectionSwitchOn delegates to the
// non-ImGui wrapper over EffectSwitchOn in menu_sections.cpp (single switch
// table) and is SEH-fenced so a Live-config fault reads as "off".
const char* NativeBridge_SectionDesc(int idx)
{
	if(idx < 0 || idx >= kSectionCount)
		return NULL;
	return s_menuSections[idx].desc;
}

int NativeBridge_SectionSw(int idx)
{
	if(idx < 0 || idx >= kSectionCount)
		return -1;
	return s_menuSections[idx].sw;
}

int NativeBridge_SectionHasSwitch(int idx)
{
	if(idx < 0 || idx >= kSectionCount)
		return 0;
	return s_menuSections[idx].sw >= 0 ? 1 : 0;
}

int NativeBridge_SectionSwitchOn(int idx)
{
	if(idx < 0 || idx >= kSectionCount)
		return 0;
	int on = 0;
	__try {
		on = MenuSectionEffectSwitchOn(s_menuSections[idx].sw) ? 1 : 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		on = 0;
	}
	return on;
}

const char* NativeBridge_RowGroup(void* row)
{
	const SettingRow* r = AsRow(row);
	return r ? r->grp : NULL;
}

// ---- A9: bounded reason / gate / lock accessors --------------------------
// Bounded copy that does not trust the source length: stops at n-1 or the
// first NUL, always NUL-terminates, returns 1 when at least one byte copied.
static int CopyBounded(char* dst, int n, const char* src)
{
	if(!dst || n <= 0)
		return 0;
	dst[0] = '\0';
	if(!src || !src[0])
		return 0;
	int i = 0;
	while(i < n - 1 && src[i]){
		dst[i] = src[i];
		i++;
	}
	dst[i] = '\0';
	return i > 0 ? 1 : 0;
}

int NativeBridge_RowInactiveReason(void* row, char* buf, int n)
{
	if(buf && n > 0)
		buf[0] = '\0';
	const SettingRow* r = AsRow(row);
	if(!r || !buf || n <= 0 || !config)
		return 0;
	int ok = 0;
	__try {
		ok = CopyBounded(buf, n, RowInactiveReason(*r));
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		buf[0] = '\0';
		ok = 0;
	}
	return ok;
}

int NativeBridge_RowHardOverride(void* row, char* eff, int effN, char* why, int whyN)
{
	if(eff && effN > 0)
		eff[0] = '\0';
	if(why && whyN > 0)
		why[0] = '\0';
	const SettingRow* r = AsRow(row);
	if(!r || !config)
		return 0;
	char effTmp[64];
	effTmp[0] = '\0';
	int hard = 0;
	__try {
		const char* whyPtr = NULL;
		if(RowHardOverride(*r, effTmp, (int)sizeof(effTmp), &whyPtr)){
			effTmp[sizeof(effTmp) - 1] = '\0';
			if(eff && effN > 0)
				CopyBounded(eff, effN, effTmp);
			if(why && whyN > 0)
				CopyBounded(why, whyN, whyPtr);
			hard = 1;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(eff && effN > 0)
			eff[0] = '\0';
		if(why && whyN > 0)
			why[0] = '\0';
		hard = 0;
	}
	return hard;
}

int NativeBridge_RowNeedsRestart(void* row)
{
	const SettingRow* r = AsRow(row);
	if(!r || !r->key)
		return 0;
	int res = 0;
	__try {
		// One shared 13-key list (menu_core.cpp), also used by the ImGui
		// RESTART badge in menu_rows.cpp - no second copy to keep in sync.
		res = MenuCore_RowNeedsRestart(r->key) ? 1 : 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		res = 0;
	}
	return res;
}

// Water style-profile override probe: row bound to a WaterProfileField whose
// override bit is set in Config::waterOverrides.
int NativeBridge_RowWaterOverride(void* row)
{
	const SettingRow* r = AsRow(row);
	if(!r || !config || r->waterField < 0 || r->waterField >= (int)WATER_FIELD_COUNT)
		return 0;
	int ov = 0;
	__try {
		ov = config->waterOverrides.IsOverridden((WaterProfileField)r->waterField) ? 1 : 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ov = 0;
	}
	return ov;
}

// Reflection style-profile override probe: row bound to a ReflectionField
// whose live value differs from the selected style constant.
int NativeBridge_RowReflectionOverride(void* row)
{
	const SettingRow* r = AsRow(row);
	if(!r || !config || r->reflField < 0 || r->reflField >= (int)REFL_FIELD_COUNT)
		return 0;
	int ov = 0;
	__try {
		ov = ReflectionFieldOverridden((ReflectionField)r->reflField) ? 1 : 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ov = 0;
	}
	return ov;
}

// A18 (ch 42): menu-side range guards shared with the ImGui draw loop.
// NULL-config safe, SEH-fenced, no heap; read/write only Config fields the
// clamp table owns.
void NativeBridge_ClampMenuRanges(void)
{
	if(!config)
		return;
	__try {
		ClampMenuRanges();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

int NativeBridge_RowIsChanged(void* row)
{
	const SettingRow* r = AsRow(row);
	if(!r || !config)
		return 0;
	int changed = 0;
	__try {
		changed = RowIsChanged(*r) ? 1 : 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		changed = 0;
	}
	return changed;
}

// A6 (ch 77 step 2): bounded changed-row enumeration over GetCoverageRows()
// (the deduped registry identity: 40 duplicated keys collapse to their first
// occurrence, same order as the All Settings tab) filtered by RowIsChanged
// (existing semantics: rows without a parser default count as changed).
// Each hit is mapped back to its GetSettingRows() index so the native page
// can address it exactly like any section row (L/R edit, Accept -> A5 row
// options, key stale guard). Walk capped 1024 coverage / 4096 registry rows,
// output capped to cap (<=512), no heap beyond the existing registry vectors,
// SEH-fenced, null-config safe.
int NativeBridge_ChangedRows(int* outIdx, int cap)
{
	int lim = 0;
	if(outIdx && cap > 0)
		lim = cap > 512 ? 512 : cap;
	if(outIdx && lim > 0){
		for(int i = 0; i < lim; i++)
			outIdx[i] = -1;
	}
	if(!config)
		return 0;
	int total = 0;
	__try {
		std::vector<SettingRow>& cov = GetCoverageRows();
		std::vector<SettingRow>& src = GetSettingRows();
		int cc = (int)cov.size();
		if(cc > 1024) cc = 1024;
		int sc = (int)src.size();
		if(sc > 4096) sc = 4096;
		int filled = 0;
		for(int i = 0; i < cc; i++){
			const SettingRow& r = cov[(size_t)i];
			if(!r.key || !r.key[0])
				continue;
			if(!RowIsChanged(r))
				continue;
			int reg = -1;
			for(int j = 0; j < sc; j++){
				const SettingRow& s = src[(size_t)j];
				if(!s.key)
					continue;
				if(s.key == r.key || strcmp(s.key, r.key) == 0){
					reg = j;
					break;
				}
			}
			if(reg < 0)
				continue;
			total++;
			if(filled < lim)
				outIdx[filled++] = reg;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		total = 0;
		if(outIdx && lim > 0){
			for(int i = 0; i < lim; i++)
				outIdx[i] = -1;
		}
	}
	return total;
}

// Same walk as the ImGui Reset-section modal (debugmenu_ui.cpp:1196-1225):
// rows on tabId (NULL/empty = every section, so a single Reset all walk uses
// the same skip rules), skip grey / no-live-ptr (NOISEQ excepted) / no parser
// default, then count rows whose value differs from the parser default.
// doReset writes those changed rows back through ResetRowToDefault.
// Bounded (4096 rows max), no heap, SEH-fenced.
static int BridgeSectionWalk(const char* tabId, int doReset, int* outTouched, int* outOk)
{
	if(outTouched)
		*outTouched = 0;
	if(outOk)
		*outOk = 0;
	if(!config)
		return 0;
	int changed = 0;
	int touched = 0;
	int ok = 0;
	__try {
		std::vector<SettingRow>& rows = GetSettingRows();
		int count = (int)rows.size();
		if(count > 4096)
			count = 4096; // bound: never walk an unbounded registry
		for(int i = 0; i < count; i++){
			const SettingRow& r = rows[(size_t)i];
			if(tabId && tabId[0] && (!r.tab || strcmp(r.tab, tabId) != 0))
				continue;
			if(RowIsGrey(r) || (!r.ptr && r.kind != RK_NOISEQ))
				continue;
			float dv = 0.0f;
			if(!RowDefaultValue(r, &dv))
				continue;
			if(!RowIsChanged(r))
				continue;
			changed++;
			if(doReset && ResetRowToDefault(r))
				touched++;
		}
		if(doReset && touched > 0)
			BridgeSyncAll(); // keep the four PresetChoice combos in step
		ok = 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
	}
	if(outTouched)
		*outTouched = touched;
	if(outOk)
		*outOk = ok;
	return changed;
}

// M2: reset every changed resettable row across all sections through the same
// bounded walk (tabId NULL = all tabs). Writes changed rows back via
// ResetRowToDefault, syncs PresetChoice combos, returns 1 when the walk
// completed; outChanged receives the rows actually reset.
int NativeBridge_ResetAll(int* outChanged)
{
	if(outChanged)
		*outChanged = 0;
	int touched = 0;
	int ok = 0;
	BridgeSectionWalk(NULL, 1, &touched, &ok);
	if(outChanged)
		*outChanged = touched;
	return ok;
}

// A10 (ch 81 step 5): map a row's onEdit pointer to its shim name for the
// `[NativeMenu] edit key=... kind=... shim=...` receipt. All per-row shims
// from the parity audit (feature-parity.md:104-125); unknown/NULL -> none.
typedef void (*BridgeRowEditFn)(void);
static const char* BridgeShimName(BridgeRowEditFn fn)
{
	if(!fn) return NULL;
	if(fn == ApplyPipelineFromMenu) return "ApplyPipelineFromMenu";
	if(fn == ApplyPipelineOverrideFromMenu) return "ApplyPipelineOverrideFromMenu";
	if(fn == Gta5ModeRowEdit) return "Gta5ModeRowEdit";
	if(fn == vanillaModeRowEdit) return "vanillaModeRowEdit";
	if(fn == treeFxRowEdit) return "treeFxRowEdit";
	if(fn == EnvMapSizeRowEdit) return "EnvMapSizeRowEdit";
	if(fn == MsaaLevelRowEdit) return "MsaaLevelRowEdit";
	if(fn == ReflectionStyleRowEdit) return "ReflectionStyleRowEdit";
	if(fn == RadiosityTypeRowEdit) return "RadiosityTypeRowEdit";
	if(fn == RadiosityFieldRowEdited) return "RadiosityFieldRowEdited";
	if(fn == WaterPresetRowEdit) return "WaterPresetRowEdit";
	if(fn == WaterPresetSyncChoice) return "WaterPresetSyncChoice";
	if(fn == IvGradePresetRowEdit) return "IvGradePresetRowEdit";
	if(fn == IvGradePresetSyncChoice) return "IvGradePresetSyncChoice";
	if(fn == IvGradeMaskRowEdit) return "IvGradeMaskRowEdit";
	if(fn == cfEnableRowIntent) return "cfEnableRowIntent";
	if(fn == diagLevelRowEdit) return "diagLevelRowEdit";
	if(fn == profilerEnableRowEdit) return "profilerEnableRowEdit";
	if(fn == profilerGpuRowEdit) return "profilerGpuRowEdit";
	return NULL;
}

int NativeBridge_RowEditShimName(void* row, char* buf, int n)
{
	if(buf && n > 0)
		buf[0] = '\0';
	const SettingRow* r = AsRow(row);
	if(!r || !buf || n <= 0)
		return 0;
	int ok = 0;
	__try {
		const char* nm = BridgeShimName(r->onEdit);
		if(nm)
			ok = CopyBounded(buf, n, nm);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		buf[0] = '\0';
		ok = 0;
	}
	return ok;
}

int NativeBridge_PresetCount(void)
{
	return (int)NUM_PRESETS;
}

const char* NativeBridge_PresetName(int idx)
{
	if(idx < 0 || idx >= (int)NUM_PRESETS)
		return NULL;
	const char* nm = NULL;
	__try {
		nm = presetNames[idx];
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		nm = NULL;
	}
	return nm;
}

// ---- A4: presets browser + apply (ch 75) ----------------------------------
// (The restart-column table kPresetColumnKeys + NativeBridge_PresetNeeds-
// Restart are gone: no native page consumes a restart claim any more - the
// RESTART badge is the ImGui row's, through MenuCore_RowNeedsRestart.)

// Bounded lookup in a NULL-terminated label table (cap 16 entries). Never
// trusts idx; returns NULL when out of range. The cap is kept explicitly so
// the old NULL for idx >= 16 survives the delegation to the shared scan.
static const char* BridgeNameAt(const char* const* names, int idx)
{
	if(idx < 0 || idx >= 16)
		return NULL;
	return MenuCore_EnumNameAt(names, idx);
}

int NativeBridge_PresetSummary(int idx, char* building, int bN,
                               char* vehicle, int vN, char* filter, int fN,
                               int* grade, int* ssao, int* trails)
{
	if(building && bN > 0) building[0] = '\0';
	if(vehicle && vN > 0)  vehicle[0] = '\0';
	if(filter && fN > 0)   filter[0] = '\0';
	if(grade)  *grade = 0;
	if(ssao)   *ssao = 0;
	if(trails) *trails = 0;
	if(idx < 0 || idx >= (int)NUM_PRESETS)
		return 0;
	int ok = 0;
	__try {
		const PresetConfig* p = &presetConfigs[idx];
		const char* bn = BridgeNameAt(s_buildNames, p->buildingPipe);
		const char* vn = BridgeNameAt(s_vehNames, p->vehiclePipe);
		const char* fn = BridgeNameAt(s_cfNames, p->colorFilter);
		if(building && bN > 0) CopyBounded(building, bN, bn ? bn : "?");
		if(vehicle && vN > 0)  CopyBounded(vehicle, vN, vn ? vn : "?");
		if(filter && fN > 0)   CopyBounded(filter, fN, fn ? fn : "?");
		if(grade)  *grade = p->ivGradeEnable ? 1 : 0;
		if(ssao)   *ssao = p->ssaoEnable ? 1 : 0;
		if(trails) *trails = p->vcsTrails ? 1 : 0;
		ok = 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(building && bN > 0) building[0] = '\0';
		if(vehicle && vN > 0)  vehicle[0] = '\0';
		if(filter && fN > 0)   filter[0] = '\0';
		if(grade)  *grade = 0;
		if(ssao)   *ssao = 0;
		if(trails) *trails = 0;
		ok = 0;
	}
	return ok;
}

// Composes the exact ImGui apply sequence (debugmenu_ui.cpp:941-980): one
// ApplyPreset, then push into engine globals, then re-derive pipeline from
// the pipes. Null config / out-of-range index returns 0 without any write.
// SEH-fenced: a fault logs [NativeMenu] preset_seh, pushes values back with
// resetValues() when possible and reports failure so the caller skips persist.
int NativeBridge_PresetApply(int idx)
{
	if(!config)
		return 0;
	if(idx < 0 || idx >= (int)NUM_PRESETS)
		return 0;
	int ok = 0;
	int failed = 0;
	__try {
		// Identity re-validation: the name tables must agree before applying.
		const char* nm = presetNames[idx];
		const char* tn = presetConfigs[idx].name;
		if(!nm || !tn || strcmp(nm, tn) != 0)
			return 0;
		ApplyPreset(config, idx);
		resetValues();
		derivePipelineFromPipes(config);
		ok = 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
		failed = 1;
	}
	if(failed){
		__try { resetValues(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		dbglog("[NativeMenu] preset_seh preset=%d", idx);
	}
	return ok;
}

// ---- A13: named custom configs (ch 84) ------------------------------------
// Fixed static storage only (cap 32 names, 64 bytes each), no heap, no STL.
// The list is refreshed only from page build / actions (never per frame).
enum { kBridgeCfgCap = 32, kBridgeCfgNameLen = MENUCORE_CFG_NAME_BUF };
static char s_bridgeCfgNames[kBridgeCfgCap][kBridgeCfgNameLen];
static int  s_bridgeCfgCount = 0;

// Build <asipath>configs\<name>.ini into a bounded MAX_PATH buffer. The name
// must pass the shared canonical validator (rejects "../", separators and
// Windows-illegal chars) and asipath must be non-empty. Returns 1 on success;
// out is pre-seeded empty on failure.
static int BridgeBuildCfgPath(const char* name, char* out, int n)
{
	if(out && n > 0)
		out[0] = '\0';
	if(!out || n <= 0)
		return 0;
	int ok = 0;
	__try {
		if(MenuCore_IsValidCfgName(name) && asipath[0]){
			int w = snprintf(out, (size_t)n, "%sconfigs\\%s.ini", asipath, name);
			if(w > 0 && w < n){
				out[n - 1] = '\0';
				ok = 1;
			}else{
				out[0] = '\0';
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		out[0] = '\0';
		ok = 0;
	}
	return ok;
}

int NativeBridge_CfgListRefresh(void)
{
	s_bridgeCfgCount = 0;
	HANDLE h = INVALID_HANDLE_VALUE;
	__try {
		if(!asipath[0])
			return 0;
		char pattern[MAX_PATH];
		int w = snprintf(pattern, sizeof(pattern), "%sconfigs\\*.ini", asipath);
		if(w <= 0 || w >= (int)sizeof(pattern))
			return 0;
		pattern[sizeof(pattern) - 1] = '\0';
		WIN32_FIND_DATAA fd;
		h = FindFirstFileA(pattern, &fd);
		if(h == INVALID_HANDLE_VALUE)
			return 0;
		do{
			if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				continue;
			const char* fn = fd.cFileName;
			int flen = 0;
			while(flen < MAX_PATH && fn[flen]) flen++;
			if(flen <= 4 || _stricmp(fn + flen - 4, ".ini") != 0)
				continue;
			int nlen = flen - 4;
			if(nlen <= 0 || nlen >= kBridgeCfgNameLen)
				continue;	// canonical validator would reject it anyway
			char nm[kBridgeCfgNameLen];
			memcpy(nm, fn, (size_t)nlen);
			nm[nlen] = '\0';
			if(!MenuCore_IsValidCfgName(nm)){
				// Legacy/invalid listed name: skip + one bounded log line.
				if(dbglog_first("NativeMenu.cfg_name_skip"))
					dbglog("[NativeMenu] config skip invalid name");
				continue;
			}
			int dup = 0;
			for(int i = 0; i < s_bridgeCfgCount; i++){
				if(strcmp(s_bridgeCfgNames[i], nm) == 0){ dup = 1; break; }
			}
			if(dup || s_bridgeCfgCount >= kBridgeCfgCap)
				continue;
			memcpy(s_bridgeCfgNames[s_bridgeCfgCount], nm, (size_t)nlen + 1);
			s_bridgeCfgCount++;
		}while(FindNextFileA(h, &fd));
		// Insertion sort A-Z (strcmp: same byte order as the overlay's
		// std::sort over std::vector<std::string>).
		for(int i = 1; i < s_bridgeCfgCount; i++){
			char key[kBridgeCfgNameLen];
			memcpy(key, s_bridgeCfgNames[i], kBridgeCfgNameLen);
			key[kBridgeCfgNameLen - 1] = '\0';
			int j = i - 1;
			while(j >= 0 && strcmp(s_bridgeCfgNames[j], key) > 0){
				memcpy(s_bridgeCfgNames[j + 1], s_bridgeCfgNames[j], kBridgeCfgNameLen);
				j--;
			}
			memcpy(s_bridgeCfgNames[j + 1], key, kBridgeCfgNameLen);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		s_bridgeCfgCount = 0;
	}
	if(h != INVALID_HANDLE_VALUE)
		FindClose(h);	// always close the find handle (also after a fault)
	return s_bridgeCfgCount;
}

const char* NativeBridge_CfgNameAt(int idx)
{
	if(idx < 0 || idx >= s_bridgeCfgCount)
		return NULL;
	return s_bridgeCfgNames[idx];
}

int NativeBridge_CfgNameIsValid(const char* name)
{
	int ok = 0;
	__try { ok = MenuCore_IsValidCfgName(name) ? 1 : 0; }
	__except(EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
	return ok;
}

int NativeBridge_CfgLoadNamed(const char* name)
{
	if(!config)
		return 0;
	char path[MAX_PATH];
	if(!BridgeBuildCfgPath(name, path, (int)sizeof(path)))
		return 0;
	int ok = 0;
	__try {
		ok = loadConfigFile(path) ? 1 : 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
	}
	return ok;
}

} // extern "C"
