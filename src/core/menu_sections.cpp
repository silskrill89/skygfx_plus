// menu_sections.cpp - part of the debug-menu family split.
// Core lives in debugmenu_ui.cpp; shared surface in menu_internal.h.
#include "menu_internal.h"
#include "menu_native.h"	// MenuBuildEffectiveSummary prototype (A7, ch 78)

// defined in src/core/debugmenu_ui.cpp (same declaration as menu_native.cpp)
extern void IniPathForSlot(int slot, char *out, int outSize);
// defined in src/core/main_config.cpp: mtime-based live INI hot-reload
// ([IniWatch]); probed once per menu frame from ImGuiMenu_DrawActivePane.
extern void ConfigIniWatch_Tick(void);

// Modes section — radio rows bound to the graphics mode manager
// (modeManager.cpp). Exactly one mode is active at a time (or none):
// clicking a row runs ModeManager_SetMode(id); clicking the ACTIVE row
// toggles the mode OFF (SetMode's same-id toggle restores the pre-mode
// Config snapshot). The lit radio reflects ModeManager_GetMode() live.
// Preset buttons — the five pipeline presets the plan asks for. PS2/Xbox/PC
// and IV go through ApplyPreset (the same path the Style combo uses);
// "Modern" has no GamePreset entry yet, so it sets the pipes directly
// (derivePipelineFromPipes() then locks pipeline=PBR + Modern colour filter).
// INI Keys tab — every row, every key, greys included. Uses the global
// settings filter at the top of the window; a greyed row has no live variable.
static void
DrawReferenceTab(void)
{
	std::vector<SettingRow> &rows = GetSettingRows();

	ImGui::TextDisabled("%d rows. Greyed rows have no live variable (startup-only / load-time-only).",
		(int)rows.size());
	DrawAccentSeparator();

	const char *filter = s_settingFilter;
	std::vector<std::string> seen;	// a key lives on >1 tab on purpose — show it once here
	std::string curTab, curGrp;
	bool headerOpen = false;
	bool haveHeader = false;

	for(size_t i = 0; i < rows.size(); i++){
		const SettingRow &r = rows[i];
		if(!RowMatches(r, filter))
			continue;
		if(RowHiddenByUiSkinGate(r))
			continue;
		const char *key = r.key ? r.key : "";
		bool dup = false;
		for(size_t k = 0; k < seen.size(); k++)
			if(seen[k] == key){ dup = true; break; }
		if(dup)
			continue;
		seen.push_back(key);

		std::string t0 = r.tab ? r.tab : "", g0 = r.grp ? r.grp : "";
		if(!haveHeader || t0 != curTab || g0 != curGrp){
			curTab = t0; curGrp = g0;
			haveHeader = true;
			std::string title = curTab + " / " + curGrp;
			headerOpen = DrawGlassCollapsingHeader(title.c_str(), true);
		}
		if(headerOpen)
			DrawSettingRow(r);
	}
	if(haveHeader)
		ImGui::TextDisabled("%d unique keys listed", (int)seen.size());
}

// Master switch behind a section: -1 = the section has no on/off switch
// (Tonemap, Water - always usable, never dimmed).
enum EffectSwitch {
	EF_SSAO = 0, EF_MOTION_BLUR, EF_GOD_RAYS, EF_HEIGHT_FOG, EF_SMAA,
	EF_PIPE_CHAIN, EF_RADIOSITY, EF_COLOUR_FILTER, EF_IV_GRADE, EF_SSS,
	EF_VCS_TRAILS, EF_DOF, EF_BLOOM, EF_SUN_SHAFTS, EF_GRAIN
};



// Custom pane bodies (each draws its own glass header):
void DrawMainPane(void);
static void DrawReferencePane(void);
static void DrawAllSettingsTab(void);	// defined below (own header inside)
static void DrawAdvancedPane(void);	// defined below (collapsible groups)
static void DrawLightingPane(void);	// defined below
static void DrawRadiosityPane(void);	// defined below (GTA V (RAGE) preset button)
static bool EffectSwitchOn(int sw);		// defined below (master-switch readout)
static void DrawMoreSettingsMenu(void);	// defined at file end (GTA V full-screen "More")

const MenuSection s_menuSections[] = {
	// --- Setup ------------------------------------------------------------
	// Rows live on the "Main" tab (DrawMainPane); id is the row tab the
	// Reset-section modal matches against, so it must be "Main", not the label.
	{ "Main", "Overview", MC_GENERAL,
	  "Master switch for every effect, pipes, rendering features and state repairs.",
	  -1, DrawMainPane },
	{ "General", "PC Quality-of-Life", MC_GENERAL,
	  "PC-parity fixes, one row each: sun/glare, sprites, vegetation, trees, reflections, startup patches, HUD & interior. "
	  "Vanilla profile: every fix row OFF + every mode row Default reproduces unmodified PC behaviour; each row's help names its consumer.",
	  -1, NULL },
	// --- Effects ------------------------------------------------------------
	{ "SMAA", "SMAA", MC_GRAPHICS,
	  "Subpixel morphological anti-aliasing. No other settings - this switch is the whole feature.",
	  EF_SMAA, NULL },
	{ "SSAO", "SSAO", MC_GRAPHICS,
	  "Screen-space ambient occlusion (quarter-res temporal). Lighting-aware: AO only darkens areas not directly lit by the sun (ssaoLightGate).",
	  EF_SSAO, NULL },
	{ "DOF", "Depth of field", MC_GRAPHICS,
	  "Focus distance / range, bokeh radius and max blur.",
	  EF_DOF, NULL },
	{ "Bloom", "Bloom", MC_GRAPHICS,
	  "Threshold, quality (mip chain depth) and intensity.",
	  EF_BLOOM, NULL },
	{ "Motion blur", "Motion blur", MC_GRAPHICS,
	  "Strength, radial, speed factor and the velocity buffer that feeds it.",
	  EF_MOTION_BLUR, NULL },
	{ "God rays", "God rays", MC_GRAPHICS,
	  "Screen-space light shafts: exposure, decay, density, weight, samples.",
	  EF_GOD_RAYS, NULL },
	{ "Sun shafts", "Sun shafts", MC_GRAPHICS,
	  "Volumetric sun shafts: density and decay.",
	  EF_SUN_SHAFTS, NULL },
	{ "Height fog", "Height fog", MC_GRAPHICS,
	  "Exponential height fog: density, falloff, colour, timecycle scale.",
	  EF_HEIGHT_FOG, NULL },
	{ "Tonemap", "Tonemap", MC_GRAPHICS,
	  "Operator LUT, adaptive exposure window and curve shaping. Always active.",
	  -1, NULL },
	{ "Film grain", "Film grain", MC_GRAPHICS,
	  "New FX grain pass (intensity) and the legacy grain kernel type.",
	  EF_GRAIN, NULL },
	{ "Colour filter", "Colour filter", MC_GRAPHICS,
	  "YCbCr grade, crop offsets and the pass gate. PBR pipes force the Modern filter.",
	  EF_COLOUR_FILTER, NULL },
	{ "GTA IV", "GTA IV", MC_GRAPHICS,
	  "GTA IV colour grade: master toggle, per-stage mask bits, grade presets and sliders.",
	  EF_IV_GRADE, NULL },
	{ "SSS", "Screen-space SSS", MC_GRAPHICS,
	  "Subsurface scattering plus the skin material enhancement.",
	  EF_SSS, NULL },
	{ "Radiosity", "Radiosity", MC_GRAPHICS,
	  "GTA V (RAGE) preset button, style, passes, intensity and the AO-gated indirect.",
	  EF_RADIOSITY, DrawRadiosityPane },
	{ "Pipe chain", "Pipe chain / SSR", MC_GRAPHICS,
	  "BRDF-classified screen-space reflections packed by the geometry pipes.",
	  EF_PIPE_CHAIN, NULL },
	{ "VCS trails", "VCS trails", MC_GRAPHICS,
	  "Trail limit, intensity and resolution.",
	  EF_VCS_TRAILS, NULL },
	{ "Water", "Water", MC_GRAPHICS,
	  "Style, quality, appearance and the feature switches of the custom water pipe. Always drawn.",
	  -1, NULL },
	{ "Clouds", "Clouds", MC_GRAPHICS,
	  "Cloud system: one switch (cloudsEnable) and the style selector (vanilla / skygfx / blend + blend amount); plus the vanilla-off switch (disableClouds).",
	  -1, NULL },
	// --- World ------------------------------------------------------------
	{ "Buildings", "Buildings", MC_GRAPHICS,
	  "Building pipe selector (PS2/Xbox/GTAIV/PBR) and the PBR building reflection terms.",
	  -1, NULL },
	{ "Vehicle", "Vehicle", MC_GRAPHICS,
	  "Vehicle pipe selector, chrome BRDF, env map / reflections, PBR vehicle terms, legacy car-pipe shading.",
	  -1, NULL },
	{ "Vegetation", "Vegetation", MC_GRAPHICS,
	  "Grass and tree features: wind, alpha profile, per-plant variance.",
	  -1, NULL },
	{ "Lighting", "Lighting", MC_GRAPHICS,
	  "Forward Plus cluster lighting and its debug view. Works with any pipeline preset.",
	  -1, DrawLightingPane },
	{ "Lighting & Sky", "Lighting & Sky", MC_GRAPHICS,
	  "Ambient, sun, lens, weather and timecycle controls.",
	  -1, NULL },
	{ "Peds", "Peds", MC_GRAPHICS,
	  "Ped render-state contracts.",
	  -1, NULL },
	{ "Shadows", "Shadows", MC_GRAPHICS,
	  "One home for the shadow family: the [Shadows] mode surface (Off/Legacy/Contract/Map, "
	  "filter, darkness, blend, pass toggles, ped/vehicle/static overrides - inert in this tree), "
	  "ped/stencil shadow quality, the startup z-offset fix, the render-state contract and the "
	  "log-based diagnostics (runbook: docs/reports/shadow-receipts-runbook.md).",
	  -1, NULL },
	// --- Diagnostics --------------------------------------------------------
	// --- System ------------------------------------------------------------
	{ "Advanced", "Advanced", MC_GRAPHICS,
	  "Textures, diagnostics, profiler, hotkeys, startup keys and full inventories.",
	  -1, DrawAdvancedPane },
	// A11 (ch 82): the seven tab="Shields" rows get a real section. Appended
	// at the end (index 28) so indices 0..27 and s_activeSection are stable.
	{ "Shields", "Shields", MC_GRAPHICS,
	  "Render-state bisect levers: sprite state shield (4-state), corona blend shield, "
	  "sprite-flush shield, effects alpha block, camera-raster repair, moon-mask alpha "
	  "bracket and skidmark alpha fix. 0 = bypass that shield's write; 1 = enforce it.",
	  -1, NULL },
	// R23 (MCLA-SA plan §8.3): race/world startup toggles. Index 29 (after
	// Shields) keeps 0..28 stable. Added to MenuNav SYSTEM so native + ImGui
	// SYSTEM tab both show it; no 8th tab/category.
	{ "RaceWorld", "Race & World", MC_GENERAL,
	  "Race mode and world add-on toggles. Changes apply after saving and restarting the game.",
	  -1, NULL },
	// UI Settings / accommodations (V4). Index 30 (appended; keeps 0..29 stable).
	{ "UISettings", "UI Settings", MC_GRAPHICS,
	  "UI style and HUD accommodations. Square radar, overlay and compass options.",
	  -1, NULL },
};

const int kSectionCount = (int)(sizeof(s_menuSections)/sizeof(s_menuSections[0]));
int  s_activeSection = 0;	// index into s_menuSections (session UI state)

// ============================================================
// GTA VI 7-tab view — ImGui overlay only, derived from the ONE shared
// MenuNav model (menu_core.h). s_menuSections[] order and contents stay
// frozen; the 7 tabs map 1:1 to MenuNav categories 0..6 in order. Each
// tab's section members are MenuNav category sections (by index into
// s_menuSections[]), and the SYSTEM tab appends the ImGui tool panes from
// kImGuiTools[] after its sections.
// ============================================================
static const int kImGuiTabCount = MENUNAV_CATEGORY_COUNT;
static const int kImGuiTabMaxMembers = MENUNAV_MAX_MEMBERS;	// hard bound for every loop
static_assert(kImGuiTabCount == MENUNAV_CATEGORY_COUNT, "tab count must equal MenuNav category count");
static_assert(kImGuiTabMaxMembers == MENUNAV_MAX_MEMBERS, "tab member bound must equal MenuNav member bound");

struct ImGuiToolDef {
	const char *id;
	const char *title;
	const char *desc;
	void (*draw)(void);
};
static const ImGuiToolDef kImGuiTools[] = {
	{ "Presets", "Presets",
	  "Apply a complete rendering preset. Presets are saved with the active configuration.",
	  ImGuiTool_DrawPresets },
	{ "Custom configs", "Custom configs",
	  "Save the current settings as a named custom configuration, or load one with Load.",
	  ImGuiTool_DrawCustomConfigs },
	{ "Reset defaults", "Reset defaults",
	  "Reset the settings in one section back to their defaults.",
	  ImGuiTool_DrawResetDefaults },
	{ "Modified settings", "Modified settings",
	  "Search and review settings that differ from their defaults. Filters apply to every tab.",
	  ImGuiTool_DrawModifiedSettings },
	{ "Info", "Info",
	  "Full settings inventory and INI keys.",
	  ImGuiTool_DrawInfo },
	{ "Diagnostics", "Diagnostics",
	  "Read-only system state and effective values.",
	  ImGuiTool_DrawDiagnostics },
	{ "System tools", "System tools",
	  "Save, reload and apply the active configuration.",
	  ImGuiTool_DrawSystemTools },
};
static const int kImGuiToolCount = (int)(sizeof(kImGuiTools) / sizeof(kImGuiTools[0]));

static const ImGuiToolDef *
ImGuiTool_Find(const char *id)
{
	if(!id)
		return NULL;
	for(int i = 0; i < kImGuiToolCount; i++)
		if(kImGuiTools[i].id && strcmp(kImGuiTools[i].id, id) == 0)
			return &kImGuiTools[i];
	return NULL;
}

bool
ImGuiMenu_IsToolId(const char *id)
{
	return ImGuiTool_Find(id) != NULL;
}

int
ImGuiMenu_FindSection(const char *id)
{
	if(!id)
		return -1;
	for(int i = 0; i < kSectionCount; i++)
		if(s_menuSections[i].id && strcmp(s_menuSections[i].id, id) == 0)
			return i;
	return -1;
}

// Category index of the SYSTEM tab (the only tab that also hosts tool
// panes). Resolved once from MenuNav; -1 if the model is corrupted.
static int
ImGuiTab_SystemCategory(void)
{
	static int cached = -2;	// -2 = not resolved yet
	if(cached != -2)
		return cached;
	cached = -1;
	for(int c = 0; c < kImGuiTabCount; c++){
		const char *nm = MenuNav_CategoryName(c);
		if(nm && strcmp(nm, "SYSTEM") == 0){
			cached = c;
			break;
		}
	}
	return cached;
}

int
ImGuiMenu_TabCount(void)
{
	return kImGuiTabCount;
}

const char *
ImGuiMenu_TabName(int tab)
{
	if(tab < 0 || tab >= kImGuiTabCount)
		return "";
	const char *nm = MenuNav_CategoryName(tab);
	return nm ? nm : "";
}

static int
ImGuiTab_MemberCount(int tab)
{
	if(tab < 0 || tab >= kImGuiTabCount)
		return 0;
	int n = MenuNav_CategorySectionCount(tab);
	if(tab == ImGuiTab_SystemCategory()){
		n += kImGuiToolCount;
		if(n > kImGuiTabMaxMembers)
			n = kImGuiTabMaxMembers;
	}
	if(n < 0 || n > kImGuiTabMaxMembers)
		n = 0;
	return n;
}

static const char *
ImGuiTab_MemberAt(int tab, int index)
{
	if(tab < 0 || tab >= kImGuiTabCount)
		return NULL;
	if(index < 0 || index >= kImGuiTabMaxMembers)
		return NULL;
	const int secCnt = MenuNav_CategorySectionCount(tab);
	if(index < secCnt){
		const int si = MenuNav_CategorySectionIndex(tab, index);
		if(si < 0 || si >= kSectionCount)
			return NULL;
		return s_menuSections[si].id;
	}
	if(tab == ImGuiTab_SystemCategory()){
		const int ti = index - secCnt;
		if(ti >= 0 && ti < kImGuiToolCount)
			return kImGuiTools[ti].id;
	}
	return NULL;
}

// Selection state: active tab, selected member per tab, active tool pane id
// (NULL while a real section is shown). s_activeSection stays a valid
// s_menuSections index at all times.
static int s_imGuiTab = 0;
static int s_imGuiTabSel[kImGuiTabCount] = { 0 };
static const char *s_imGuiToolId = NULL;
static bool s_imGuiTabStateReady = false;

// GTA V-style full-screen settings overlay state (menu-parity sweep,
// docs/reports/menu-parity-gtav.md): s_moreOpen is set by the "More >"
// button at the end of the Advanced pane and consumed by
// DrawMoreSettingsMenu() at the file end (drawn from ImGuiMenu_DrawTabs);
// Back / ESC / the frame-gap guard clear it. s_moreCat is the selected
// left-column category (MenuNav index). Session-only UI state, exactly
// like s_imGuiTab / s_imGuiToolId above.
static bool s_moreOpen = false;
static int  s_moreCat = 0;

static void
ImGuiTab_ApplyMember(int tab, int member)
{
	if(tab < 0 || tab >= kImGuiTabCount)
		return;
	const int cnt = ImGuiTab_MemberCount(tab);
	if(cnt <= 0)
		return;
	if(member < 0 || member >= cnt)
		member = 0;
	const char *id = ImGuiTab_MemberAt(tab, member);
	if(!id)
		return;
	s_imGuiTab = tab;
	s_imGuiTabSel[tab] = member;
	const int sec = ImGuiMenu_FindSection(id);
	if(sec >= 0){
		s_activeSection = sec;
		s_imGuiToolId = NULL;
	}else if(ImGuiMenu_IsToolId(id)){
		s_imGuiToolId = id;	// keep s_activeSection as the last real section
	}else{
		if(dbglog_throttle("imgui_tab_unknown"))
			dbglog("[ImGuiMenu] tab '%s' member '%s' has no section or tool body",
				ImGuiMenu_TabName(tab), id);
		s_imGuiToolId = NULL;
	}
	s_imGuiTabStateReady = true;
}

static void
ImGuiTab_EnsureState(void)
{
	// One-time integrity check of the shared nav model (pure, no alloc).
	static bool s_navChecked = false;
	if(!s_navChecked){
		s_navChecked = true;
		if(!MenuNav_SelfCheck() && dbglog_throttle("menunav_selfcheck"))
			dbglog("[ImGuiMenu] MenuNav self-check FAILED (section coverage/bounds)");
	}
	if(s_activeSection < 0 || s_activeSection >= kSectionCount)
		s_activeSection = 0;
	if(s_imGuiTab < 0 || s_imGuiTab >= kImGuiTabCount)
		s_imGuiTab = 0;
	if(!s_imGuiTabStateReady){
		ImGuiTab_ApplyMember(0, 0);
		return;
	}
	if(s_imGuiToolId){
		if(ImGuiMenu_IsToolId(s_imGuiToolId))
			return;
		s_imGuiToolId = NULL;
	}
	// Keep tab/sel coherent if s_activeSection was changed outside the nav.
	const char *cur = ImGuiTab_MemberAt(s_imGuiTab, s_imGuiTabSel[s_imGuiTab]);
	if(ImGuiMenu_FindSection(cur) != s_activeSection){
		for(int t = 0; t < kImGuiTabCount; t++){
			const int cnt = ImGuiTab_MemberCount(t);
			for(int m = 0; m < cnt; m++){
				if(ImGuiMenu_FindSection(ImGuiTab_MemberAt(t, m)) == s_activeSection){
					s_imGuiTab = t;
					s_imGuiTabSel[t] = m;
					return;
				}
			}
		}
	}
}

// ------------------------------------------------------------
// ON/OFF pill - colour-coded state readout for the section list.
// Same pill geometry as DrawStatusBadge (draw-list only, anchored to the
// previous item's line) but the tint is the palette's semantic
// ok/textDisabled pair: green = the effect is running, grey = it is off
// (its values can still be staged).
// rightScreenX > 0 aligns the pill's right edge to that screen coordinate
// and is honoured exactly - both callers anchor it to a full-width band
// (the nav Selectable / the pane title), so unlike DrawStatusBadge there
// is no inline fallback that could push the pill outside the band.
// Lives in this TU (not the theme) because it encodes menu semantics, and
// the theme header needs no edit for it: it is built from the exported
// g_dmPalette / DmColU32 / DmMix helpers alone.
// ------------------------------------------------------------
static const char *const kOnOffText[2] = { "OFF", "ON" };

static void
DrawOnOffPill(bool on, float rightScreenX)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	const DmPalette &p = g_dmPalette;
	const char *text = kOnOffText[on ? 1 : 0];
	const ImU32 tint = on ? p.ok : p.textDisabled;
	const ImVec2 ts = ImGui::CalcTextSize(text);
	const float padX = 6.0f;
	const float h = ts.y + 3.0f;
	const float w = ts.x + padX * 2.0f;

	const ImVec2 lastMin = ImGui::GetItemRectMin();
	const ImVec2 lastMax = ImGui::GetItemRectMax();
	const float y = (lastMin.y + lastMax.y) * 0.5f - h * 0.5f;
	const float x = (rightScreenX > 0.0f) ? (rightScreenX - w)
	                                      : (lastMax.x + 8.0f);

	const ImVec2 a(x, y);
	const ImVec2 b(x + w, y + h);
	ImDrawList *dl = ImGui::GetWindowDrawList();
	const float r = h * 0.5f;

	dl->AddRectFilled(a, b, DmColU32(tint, on ? 0.20f : 0.10f), r);
#if IMGUI_VERSION_NUM >= 19208
	dl->AddRect(a, b, DmColU32(tint, on ? 0.75f : 0.45f), r, 1.0f);
#else
	dl->AddRect(a, b, DmColU32(tint, on ? 0.75f : 0.45f), r, 0, 1.0f);
#endif
	dl->AddText(ImVec2(a.x + padX, a.y + (h - ts.y) * 0.5f),
		DmColU32(DmMix(tint, p.textPrimary, 0.34f), 1.0f), text);
}

// ============================================================
// MISSING-FEATURE BACKFILL ROWS (audit: docs/reports/imgui-audit-fix.md)
//
// Live Config keys that readIniFile parses AND saveConfigTo persists but
// that BuildSettingRows (menu_settings.cpp, other lane) never registered,
// so they were invisible in the ImGui menu. They are appended to the
// owning section's pane here - the row-registration table itself is not
// edited. Reset / "Changed only" work through the shared kKeyDefaults
// table in menu_core.cpp; save works because saveConfigTo already writes
// every key below. Grouped contiguously per (tab, grp) as DrawRowsFrom
// requires.
// ============================================================
static void
BackfillRow(std::vector<SettingRow> &v, const char *tab, const char *grp,
            const char *key, const char *label, RowKind kind, void *ptr,
            float lo, float hi, const char *note)
{
	SettingRow r;
	memset(&r, 0, sizeof(r));
	r.tab = tab; r.grp = grp; r.key = key; r.label = label;
	r.kind = kind; r.ptr = ptr; r.lo = lo; r.hi = hi;
	r.names = NULL; r.base = 0; r.onEdit = NULL; r.note = note;
	r.gate = MenuCore_RowGatesFor(key);
	r.waterField = -1; r.reflField = -1;
	v.push_back(r);
}

static const std::vector<SettingRow> &
ImGuiMenu_BackfillRows(void)
{
	static std::vector<SettingRow> rows;
	static Config *rowsCfg = NULL;
	if(!config)
		return rows;
	if(!rows.empty() && rowsCfg == config)	// Config selector moved -> re-resolve
		return rows;
	rows.clear();
	rowsCfg = config;

	// --- Water: wave shape + reflection far clip (custom water pipe) ------
	BackfillRow(rows, "Water", "Waves & far clip (custom water pipe)",
		"waterWaveHeight", "Wave height", RK_FLOAT, &config->waterWaveHeight,
		0.0f, 10.0f, "Metres of vertex displacement (0 = off). water pipe only.");
	BackfillRow(rows, "Water", "Waves & far clip (custom water pipe)",
		"waterWaveScale", "Wave scale", RK_FLOAT, &config->waterWaveScale,
		0.0f, 10.0f, "Wavelength/frequency multiplier for both waves.");
	BackfillRow(rows, "Water", "Waves & far clip (custom water pipe)",
		"waterWaveSpeed", "Wave speed", RK_FLOAT, &config->waterWaveSpeed,
		0.0f, 10.0f, "Wave animation speed multiplier.");
	BackfillRow(rows, "Water", "Waves & far clip (custom water pipe)",
		"waterWaveLength", "Wave length", RK_FLOAT, &config->waterWaveLength,
		1.0f, 256.0f, "Primary wavelength in metres (second wave = length/2, default 34).");
	BackfillRow(rows, "Water", "Waves & far clip (custom water pipe)",
		"waterWaveRate", "Wave rate", RK_FLOAT, &config->waterWaveRate,
		0.0f, 10.0f, "Angular-rate multiplier for both waves (default 1).");
	BackfillRow(rows, "Water", "Waves & far clip (custom water pipe)",
		"waterReflectionFarClip", "Reflection far clip", RK_FLOAT,
		&config->waterReflectionFarClip, 100.0f, 8000.0f,
		"Far clip of the reflected view (default 1000).");

	// --- SSS: hair enhancement --------------------------------------------
	BackfillRow(rows, "SSS", "Hair enhancement",
		"hairEnhanceEnable", "Hair enhance", RK_BOOL, &config->hairEnhanceEnable,
		0, 0, "Anisotropic hair highlight + hair SSS pass (default on).");
	BackfillRow(rows, "SSS", "Hair enhancement",
		"hairAnisotropicPower", "Anisotropic power", RK_FLOAT,
		&config->hairAnisotropicPower, 0.0f, 128.0f,
		"Highlight sharpness (ULTRA default 48).");
	BackfillRow(rows, "SSS", "Hair enhancement",
		"hairAnisotropicStrength", "Anisotropic strength", RK_FLOAT,
		&config->hairAnisotropicStrength, 0.0f, 2.0f,
		"Highlight intensity (ULTRA default 0.4).");
	BackfillRow(rows, "SSS", "Hair enhancement",
		"hairSSSStrength", "Hair SSS strength", RK_FLOAT,
		&config->hairSSSStrength, 0.0f, 1.0f,
		"Hair subsurface scattering strength 0..1 (default 0.15).");

	// --- Vegetation: enhancement set ---------------------------------------
	BackfillRow(rows, "Vegetation", "Vegetation enhancement",
		"vegetationEnhanceEnable", "Vegetation enhance", RK_BOOL,
		&config->vegetationEnhanceEnable, 0, 0,
		"Foliage translucency + ambient boost pass (default on).");
	BackfillRow(rows, "Vegetation", "Vegetation enhancement",
		"vegetationAmbientBoost", "Ambient boost", RK_FLOAT,
		&config->vegetationAmbientBoost, 0.0f, 3.0f,
		"Ambient light multiplier for vegetation (default 1.3).");
	BackfillRow(rows, "Vegetation", "Vegetation enhancement",
		"vegetationSSSStrength", "SSS strength", RK_FLOAT,
		&config->vegetationSSSStrength, 0.0f, 1.0f,
		"Leaf translucency strength 0..1 (default 0.2).");
	BackfillRow(rows, "Vegetation", "Vegetation enhancement",
		"treeAlphaMipBoost", "Tree alpha mip boost", RK_BOOL,
		&config->treeAlphaMipBoost, 0, 0,
		"Q28: mip-compensated foliage cutout ref; 0 restores pre-Q28.");

	// --- Shadows: bias model + sun shadow switch ---------------------------
	BackfillRow(rows, "Shadows", "Bias model & sun shadows",
		"sunShadowEnable", "Sun shadows", RK_BOOL, &config->sunShadowEnable,
		0, 0, "Enable the sun shadow path (default off = today's behaviour).");
	BackfillRow(rows, "Shadows", "Bias model & sun shadows",
		"shadowBiasModel", "Bias model", RK_BOOL, &config->shadowBiasModel,
		0, 0, "0 = legacy bias path (no new device state), 1 = elevation/precision-scaled model.");
	BackfillRow(rows, "Shadows", "Bias model & sun shadows",
		"shadowBiasLift", "Bias lift", RK_FLOAT, &config->shadowBiasLift,
		0.5f, 2.0f, "Scales the decal vertex lift (parse clamp 0.5..2.0, default 1.0).");
	BackfillRow(rows, "Shadows", "Bias model & sun shadows",
		"shadowBiasSlope", "Bias slope", RK_FLOAT, &config->shadowBiasSlope,
		0.0f, 4.0f, "Slope-scaled bias (parse clamp 0..4, default 1.0).");

	// --- Race & World: rubberband + debug ----------------------------------
	BackfillRow(rows, "RaceWorld", "Rubberband & debug",
		"raceRubberbandStrength", "Rubberband strength", RK_FLOAT,
		&config->raceRubberbandStrength, 0.0f, 1.0f,
		"0..1 multiplier on the configured rubberband strength (default 1.0).");
	BackfillRow(rows, "RaceWorld", "Rubberband & debug",
		"raceGateDebug", "Gate debug", RK_BOOL, &config->raceGateDebug,
		0, 0, "Race gate debug draw (default off).");
	BackfillRow(rows, "RaceWorld", "Rubberband & debug",
		"raceProgress", "Race progress (stored)", RK_STATIC, &config->raceProgress,
		0, 0, "Stored race progress/version int. Read-only here; written by race mode.");

	// --- Buildings: splat / TAC guards -------------------------------------
	BackfillRow(rows, "Buildings", "Splat & TAC guards",
		"bldSplatTerrainOnly", "Splat terrain only", RK_BOOL,
		&config->bldSplatTerrainOnly, 0, 0,
		"Q24: 0 = today's behaviour, 1 = terrain-class splat only.");
	BackfillRow(rows, "Buildings", "Splat & TAC guards",
		"bldTacOpaqueAlphaGuard", "TAC opaque alpha guard", RK_BOOL,
		&config->bldTacOpaqueAlphaGuard, 0, 0,
		"Q30: guard the TAC_OPAQUE always-bypass (default on).");

	// --- Advanced: runtime toggles backported from the native menu ---------
	BackfillRow(rows, "Advanced", "Runtime toggles (backported)",
		"depthPrepassEnable", "Depth prepass", RK_BOOL, &config->depthPrepassEnable,
		0, 0, "Depth prepass pass gate (default off).");
	BackfillRow(rows, "Advanced", "Runtime toggles (backported)",
		"rwFixesEnable", "RW fixes", RK_BOOL, &config->rwFixesEnable,
		0, 0, "RW render-state fix bundle (default on).");
	BackfillRow(rows, "Advanced", "Runtime toggles (backported)",
		"ededWindEnable", "EDED wind", RK_BOOL, &config->ededWindEnable,
		0, 0, "Q43: 0 = off (default), 1 = enable EDED wind.");
	return rows;
}

// Draw the backfill rows that belong to `tab` (empty vector = no-op).
static void
DrawBackfillForTab(const char *tab, const char *filter)
{
	if(!tab)
		return;
	const std::vector<SettingRow> &rows = ImGuiMenu_BackfillRows();
	if(rows.empty())
		return;
	DrawRowsFrom(rows, tab, filter);
}

// Shared pane head: glass title band + ON/OFF pill (switchable sections),
// accent separator, the "section is off" hint and the description. Both the
// generic DrawSectionPane and the custom Radiosity pane start with it.
static void
DrawSectionPaneHead(const MenuSection &s)
{
	const bool on = EffectSwitchOn(s.sw);
	const char *label = s.label ? s.label : "?";

	DrawGlassHeader(label, ImVec2(0.0f, 28.0f));
	if(s.sw >= 0)
		DrawOnOffPill(on, ImGui::GetItemRectMax().x - 8.0f);
	DrawAccentSeparator();
	if(!on){
		char hint[192];
		snprintf(hint, sizeof(hint),
			"%s is off. The settings below are still editable; turn it on in Main.",
			label);
		ImGui::TextDisabled("%s", hint);
		DrawAccentSeparator();
	}
	if(s.desc && s.desc[0])
		ImGui::TextDisabled("%s", s.desc);
}

// Generic pane body: the shared head, then the rows in a per-section child
// (scroll position never carries over between sections).
void
DrawSectionPane(const MenuSection &s)
{
	DrawSectionPaneHead(s);
	// Per-section child id so the scroll position does not carry over
	// between sections (same rule the old per-tab effect bodies used).
	std::string bodyId = std::string("##secbody_") + (s.id ? s.id : "");
	ImGui::BeginChild(bodyId.c_str(), ImVec2(0.0f, 0.0f));
	DrawRowsForTab(s.id, s_settingFilter);
	DrawBackfillForTab(s.id, s_settingFilter);	// audit backfill rows
	ImGui::EndChild();
}

// ============================================================
// DEDICATED RADIOSITY PANE - the GTA V (RAGE) preset button sits
// ABOVE the row child (always visible, never scrolled away); every
// param stays an individually editable row below it. The button only
// stages in-memory Config values through the existing style-profile
// path (RadiosityTypeRowEdit -> RadiosityWriteValues -> resetValues,
// i.e. config + the engine's cached copies - NO INI write); the
// footer Save persists them. See docs/reports/radiosity-tab.md.
// ============================================================
static void
DrawRadiosityPane(void)
{
	const int si = ImGuiMenu_FindSection("Radiosity");
	if(si < 0)
		return;	// registry corrupted: fall back to silence, never a bad index
	DrawSectionPaneHead(s_menuSections[si]);

	if(config){
		if(ImGui::Button("GTA V (RAGE)")){
			// Stage the RAGE (GTA V) entry of the radiosity style profile:
			// the same eight-field baseline the "Radiosity style" combo
			// applies, located by NAME so a table reorder cannot misbind.
			for(int i = 0; s_radTypeNames[i]; i++){
				if(strcmp(s_radTypeNames[i], "RAGE (GTA V)") == 0){
					s_radChoice.active = i;
					RadiosityTypeRowEdit();	// writes the 8 fields + resetValues()
					break;
				}
			}
		}
		if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip(
				"GTA V (RAGE) radiosity baseline: shader path, 4 soft accumulation\n"
				"passes, AO-gated indirect - a STARTING POINT, not a locked preset.\n"
				"CLICKING OVERWRITES the values below; tune the sliders afterwards to\n"
				"push the look further, then Save to persist (nothing is written now).");
		DrawAccentSeparator();
	}

	// Same body as DrawSectionPane (own child id so the scroll position is
	// independent of the generic pane's).
	std::string bodyId = std::string("##secbody_") + (s_menuSections[si].id ? s_menuSections[si].id : "");
	ImGui::BeginChild(bodyId.c_str(), ImVec2(0.0f, 0.0f));
	DrawRowsForTab(s_menuSections[si].id, s_settingFilter);
	DrawBackfillForTab(s_menuSections[si].id, s_settingFilter);
	ImGui::EndChild();
}

static void
DrawLightingPane(void)
{
	DrawGlassHeader("Lighting", ImVec2(0.0f, 28.0f));
	DrawAccentSeparator();
	ImGui::TextDisabled("Forward+ clustered lighting is independent of the pipe preset; deferred post-effects stay hybrid-compatible when enabled.");
	DrawAccentSeparator();
	if(config->forwardPlusEnable){
		char fpLine[320];
		ForwardPlus_StatsText(fpLine, sizeof(fpLine));
		ImGui::TextDisabled("%s", fpLine);
		DrawAccentSeparator();
	}
	// Lamp path diagnostics. The LAMP-1..3 probe lanes publish no globals
	// yet, so this is a placeholder note instead of an invented counter.
	ImGui::TextDisabled("Lamp path: probe counters not exported yet (LAMP-1..3).");
	DrawAccentSeparator();
	DrawRowsForTab("Lighting", s_settingFilter);
}

static void
DrawAdvancedPane(void)
{
	std::vector<SettingRow> &rows = GetSettingRows();
	// A11 (ch 82): Shields rows moved to their own section; no duplicate here.
	if(DrawGlassCollapsingHeader("Textures, diagnostics, hotkeys & profiler", true))
		DrawRowsFrom(rows, "Advanced", s_settingFilter);
	// Audit backfill (docs/reports/imgui-audit-fix.md): live keys the row
	// table never registered - drawn through the same row path (its own
	// group header comes from DrawRowsFrom).
	DrawBackfillForTab("Advanced", s_settingFilter);
	// Backported from the pre-port Utility tab: live noise tile readout +
	// manual regen (same GenerateUtilityTexture path refreshIni takes).
	ImGui::TextDisabled("Noise tile: %dx%d (%s)", g_CurrentNoiseSize, g_CurrentNoiseSize,
		g_pUtilityNoise ? "resident" : "MISSING");
	ImGui::SameLine();
	if(ImGui::Button("Regenerate noise now")){
		int q = menuGetNoiseQuality();
		GenerateUtilityTexture(q <= 0 ? 32 : (q == 1 ? 128 : (q == 2 ? 512 : 1024)));
	}
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Runs the same GenerateUtilityTexture() path\nrefreshIni() takes on F11 (RW must be up - it is, we're drawing).");
	// INI Keys and All Settings now live under SYSTEM -> Info (view-level IA).

	// ============================================================
	// "More >" - the GTA V-style full-screen settings menu (parity sweep).
	// Sits at the END of Advanced: everything above stays the regular
	// master-detail menu; this one button swaps the whole window for the
	// full-screen two-pane clone (left = category points, right = that
	// category's settings). Drawn by DrawMoreSettingsMenu() from
	// ImGuiMenu_DrawTabs() while s_moreOpen is set; Back / ESC returns.
	// ============================================================
	DrawAccentSeparator();
	if(ImGui::Button("More >", ImVec2(-1.0f, 0.0f))){
		s_moreOpen = true;
		// Land on the category the user is reading right now (Advanced lives
		// in SYSTEM), clamped against the shared MenuNav model.
		s_moreCat = (s_imGuiTab >= 0 && s_imGuiTab < MENUNAV_CATEGORY_COUNT)
			? s_imGuiTab : 0;
		if(dbglog_throttle("menu_more_open"))
			dbglog("[ImGuiMenu] More menu open (GTA V-style full-screen settings, cat=%s)",
				MenuNav_CategoryName(s_moreCat) ? MenuNav_CategoryName(s_moreCat) : "?");
	}
	if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip(
			"Open the full-screen GTA V-style settings menu:\n"
			"LEFT = category list (DISPLAY ... SYSTEM), RIGHT = that category's\n"
			"sections and rows, footer = Save bar + Back. Back or ESC returns\n"
			"here. Edits, Save, [CfgSave] and [IniWatch] behave exactly as in\n"
			"this menu - it is the same row registry, full-screen.");
}

// LEFT column: category-grouped section list. Selectables are nav-focusable
// (NavEnableKeyboard is set at init): Up/Down move focus, Enter opens. A
// section whose effect is off keeps its label dimmed but stays selectable
// (values can be staged before the effect is on), and its pill reads OFF.
void
DrawSectionNav(void)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	ImGuiTab_EnsureState();
	// Adaptive nav width: readable at 1080p (256) and on a 640x448 display
	// (narrower nav so the detail pane stays usable).
	const float availW = ImGui::GetContentRegionAvail().x;
	float navW = 256.0f;
	if(availW > 0.0f && availW < 760.0f){
		navW = availW * 0.30f;
		if(navW < 132.0f)
			navW = 132.0f;
		if(navW > 256.0f)
			navW = 256.0f;
	}
	if(availW > 0.0f && navW > availW * 0.45f)
		navW = availW * 0.45f;
	ImGui::BeginChild("SectionNav", ImVec2(navW, 0.0f), ImGuiChildFlags_Borders);
	// Taller nav rows for the larger window: +2px vertical frame padding on
	// every Selectable gives each label a bigger, easier hit target.
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
		ImVec2(ImGui::GetStyle().FramePadding.x, ImGui::GetStyle().FramePadding.y + 2.0f));
	ImGui::PushItemWidth(navW - 16.0f);

	const int tab = (s_imGuiTab >= 0 && s_imGuiTab < kImGuiTabCount) ? s_imGuiTab : 0;
	ImGui::TextDisabled("%s", ImGuiMenu_TabName(tab));
	ImGui::Separator();

	const int cnt = ImGuiTab_MemberCount(tab);
	for(int m = 0; m < cnt; m++){
		const char *id = ImGuiTab_MemberAt(tab, m);
		if(!id)
			continue;
		const ImGuiToolDef *tool = ImGuiTool_Find(id);
		if(tool){
			const bool sel = (s_imGuiToolId && strcmp(s_imGuiToolId, id) == 0);
			char label[128];
			snprintf(label, sizeof(label), "%s###tool_%s",
				tool->title ? tool->title : id, id);
			if(ImGui::Selectable(label, sel))
				ImGuiTab_ApplyMember(tab, m);
			if(ImGui::IsItemHovered()){
				char tip[512];
				snprintf(tip, sizeof(tip), "%s\n%s",
					tool->title ? tool->title : id, tool->desc ? tool->desc : "");
				ImGui::SetTooltip("%s", tip);
			}
			continue;
		}
		const int si = ImGuiMenu_FindSection(id);
		if(si < 0){
			if(dbglog_throttle("imgui_nav_missing"))
				dbglog("[ImGuiMenu] tab '%s' lists unknown member '%s' - skipped",
					ImGuiMenu_TabName(tab), id);
			continue;
		}
		const MenuSection &s = s_menuSections[si];
		const bool on = EffectSwitchOn(s.sw);
		const bool sel = (s_imGuiToolId == NULL && si == s_activeSection);
		const char *secLabel = s.label ? s.label : "?";
		const char *secDesc = s.desc ? s.desc : "";

		char label[128];
		snprintf(label, sizeof(label), "%s###sec_%s", secLabel, s.id ? s.id : "");
		if(!on)
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		if(ImGui::Selectable(label, sel))
			ImGuiTab_ApplyMember(tab, m);
		if(!on)
			ImGui::PopStyleColor();

		// Status pill at the selectable's right edge (draw-list only - the
		// selectable itself stays the single hit target, so clicking the
		// pill still opens the section).
		if(s.sw >= 0)
			DrawOnOffPill(on, ImGui::GetItemRectMax().x - 4.0f);

		if(ImGui::IsItemHovered()){
			char tip[512];
			if(s.sw >= 0 && !on)
				snprintf(tip, sizeof(tip), "%s (currently off)\n%s", secLabel, secDesc);
			else
				snprintf(tip, sizeof(tip), "%s\n%s", secLabel, secDesc);
			ImGui::SetTooltip("%s", tip);
		}
	}
	ImGui::PopItemWidth();
	ImGui::PopStyleVar();
	ImGui::EndChild();
}

// ============================================================
// MAIN PANE + the switchboard (left detail body for "Main")

// Live state of a tab's master switch — the same variable the main-pane
// toggle writes, so the two can never disagree.
static bool
EffectSwitchOn(int sw)
{
	if(!config)
		return sw < 0;	// no config yet: only switchless sections read as available
	switch(sw){
	case EF_SSAO:          return config->ssaoEnable != 0;
	case EF_MOTION_BLUR:   return config->motionBlurEnable != 0;
	case EF_GOD_RAYS:      return config->godRaysEnable != 0;
	case EF_HEIGHT_FOG:    return config->heightFogEnable != 0;
	case EF_SMAA:          return config->smaaEnable != 0;
	case EF_PIPE_CHAIN:    return config->pipeChainEnable != 0;
	case EF_RADIOSITY:     return config->doRadiosity != 0;
	case EF_COLOUR_FILTER: return config->colorFilterEnable != 0;
	case EF_IV_GRADE:      return config->ivGradeEnable != 0;
	case EF_SSS:           return config->sssEnable != 0;
	case EF_VCS_TRAILS:    return config->vcsTrails != 0;
	case EF_DOF:           return config->dofEnable != 0;
	case EF_BLOOM:         return config->bloomEnable != 0;
	case EF_SUN_SHAFTS:    return config->sunShaftsEnable != 0;
	case EF_GRAIN:         return config->grainEnable != 0;
	default:               return true;	// no switch -> always available
	}
}

// A12 (ch 83 step 1): non-ImGui wrapper over EffectSwitchOn so the native
// bridge reads section switch state from the same table (no duplicate switch
// logic, no ImGui dependency). Null config falls back to sw < 0 inside
// EffectSwitchOn.
bool
MenuSectionEffectSwitchOn(int sw)
{
	return EffectSwitchOn(sw);
}

// Menu-side re-clamps, run once per frame while the menu is open. They keep
// the sliders from DISPLAYING out-of-range values written by a writer the
// load-time clamp can't see, and they are the menu half of the black-screen
// fix: Min exposure is [-0.5..0.5], Max exposure [-0.5..1.0], Min <= Max
// (pinned by setting Min = Max), curve lows/highs stay inside [-1..1] and
// curve mid inside [0..1]. They match main_config.cpp's
// clampTonemapExposureRanges.
void
ClampMenuRanges(void)
{
	if(!config){
		if(dbglog_throttle("menu_clamp_noconfig"))
			dbglog("[Menu] ClampMenuRanges skipped: config is null");
		return;
	}
	// SSAO power is a gamma on occlusion — load/reload/save clamp [0.5..4.0]
	// (9.237 turned mild AO into a hard object-shaped silhouette).
	if(config->ssaoPower < 0.5f || config->ssaoPower > 4.0f){
		if(dbglog_throttle("ssaop_clamp"))
			dbglog("[Menu] ssaoPower=%.3f outside [0.5..4.0], clamping", config->ssaoPower);
		config->ssaoPower = (config->ssaoPower < 0.5f) ? 0.5f : 4.0f;
	}

	// Env reflection sliders are hard-ranged [0..0.4] in readIni/refresh/save,
	// except legacyCompat INIs (envFresnel legacy default is 0.7; main_config
	// clampEnvSliderRanges skips it, so the menu must too or opening the menu
	// rewrites a legacy look).
	if(!config->legacyCompat && (config->envFresnel < 0.0f || config->envFresnel > 0.4f)){
		if(dbglog_throttle("envf_clamp"))
			dbglog("[Menu] envFresnel=%.3f outside [0..0.4], clamping", config->envFresnel);
		config->envFresnel = (config->envFresnel < 0.0f) ? 0.0f : 0.4f;
	}
	if(!config->legacyCompat && (config->envPower < 1.0f || config->envPower > 128.0f)){
		if(dbglog_throttle("envp_clamp"))
			dbglog("[Menu] envPower=%.3f outside [1..128], clamping", config->envPower);
		config->envPower = (config->envPower < 1.0f) ? 1.0f : 128.0f;
	}
	if(config->vehEnvIntensity < 0.0f || config->vehEnvIntensity > 0.4f){
		if(dbglog_throttle("envi_clamp"))
			dbglog("[Menu] vehEnvIntensity=%.3f outside [0..0.4], clamping", config->vehEnvIntensity);
		config->vehEnvIntensity = (config->vehEnvIntensity < 0.0f) ? 0.0f : 0.4f;
	}
	if(config->vehChromeEnvThreshold < 0.0f){
		if(dbglog_throttle("vchrome_thresh_clamp"))
			dbglog("[Menu] vehChromeEnvThreshold=%.3f < 0, clamping", config->vehChromeEnvThreshold);
		config->vehChromeEnvThreshold = 0.0f;
	}
	if(config->ambientFloor < 0.0f || config->ambientFloor > 0.2f){
		if(dbglog_throttle("ambfloor_clamp"))
			dbglog("[Menu] ambientFloor=%.3f outside [0..0.2], clamping", config->ambientFloor);
		config->ambientFloor = (config->ambientFloor < 0.0f) ? 0.0f : 0.2f;
	}
	// State-integrity keys are 0/1 in readIniFile.
	struct { int *v; const char *tag; } stateBits[] = {
		{ &config->texAlphaClassify, "texAlphaClassify" },
		{ &config->stateBaselineEnable, "stateBaselineEnable" },
		{ &config->defaultCbShaderHygiene, "defaultCbShaderHygiene" },
		{ &config->pedOpaqueContract, "pedOpaqueContract" },
		{ &config->spriteStateShield, "spriteStateShield" },
		{ &config->pipeChainReflEnable, "pipeChainReflEnable" },
	};
	for(size_t i = 0; i < sizeof(stateBits)/sizeof(stateBits[0]); i++){
		if(*stateBits[i].v < 0 || *stateBits[i].v > 1){
			if(dbglog_throttle("statebit_clamp"))
				dbglog("[Menu] %s=%d outside [0..1], clamping", stateBits[i].tag, *stateBits[i].v);
			*stateBits[i].v = (*stateBits[i].v < 0) ? 0 : 1;
		}
	}
	// Texture pattern breakup (de-tile): ranges MUST match main_config.cpp's
	// clampDetileConfig (gate 0/1, strength 0..1; NaN strength reads as 0).
	if(config->textureDetile < 0 || config->textureDetile > 1){
		if(dbglog_throttle("detile_clamp"))
			dbglog("[Menu] textureDetile=%d outside [0..1], clamping", config->textureDetile);
		config->textureDetile = (config->textureDetile < 0) ? 0 : 1;
	}
	if(!(config->textureDetileStrength == config->textureDetileStrength) ||
	   config->textureDetileStrength < 0.0f || config->textureDetileStrength > 1.0f){
		if(dbglog_throttle("detile_clamp"))
			dbglog("[Menu] textureDetileStrength=%.3f outside [0..1], clamping",
			       (double)config->textureDetileStrength);
		config->textureDetileStrength =
			(config->textureDetileStrength > 1.0f) ? 1.0f : 0.0f;
	}
	// Detail-map intensity multiplier: range MUST match main_config.cpp's
	// clampDetailMapIntensity (0..3; NaN reads as neutral 1.0).
	if(!(config->detailMapIntensity == config->detailMapIntensity) ||
	   config->detailMapIntensity < 0.0f || config->detailMapIntensity > 3.0f){
		if(dbglog_throttle("detailmap_clamp"))
			dbglog("[Menu] detailMapIntensity=%.3f outside [0..3], clamping",
			       (double)config->detailMapIntensity);
		if(!(config->detailMapIntensity == config->detailMapIntensity))
			config->detailMapIntensity = 1.0f;
		else
			config->detailMapIntensity =
				(config->detailMapIntensity > 3.0f) ? 3.0f : 0.0f;
	}
	if(g_waterFresnelSplit < 0 || g_waterFresnelSplit > 1){
		if(dbglog_throttle("wfresnel_split_clamp"))
			dbglog("[Menu] waterFresnelSplit=%d outside [0..1], clamping", g_waterFresnelSplit);
		g_waterFresnelSplit = g_waterFresnelSplit < 0 ? 0 : 1;
	}
	// chrome params — ranges must match main.cpp clampChromeParams
	{
		struct { float *v; float lo; float hi; } chromeRanges[] = {
			{ &config->chromeF0,        0.0f, 1.0f },
			{ &config->chromeGloss,     0.0f, 1.0f },
			{ &config->chromeMetallic,  0.0f, 1.0f },
			{ &config->chromeEnvBoost,  0.0f, 4.0f },
			{ &config->chromeClearcoat, 0.0f, 1.0f },
		};
		for(size_t i = 0; i < sizeof(chromeRanges)/sizeof(chromeRanges[0]); i++){
			float *v = chromeRanges[i].v;
			if(*v < chromeRanges[i].lo || *v > chromeRanges[i].hi){
				if(dbglog_throttle("chrome_clamp"))
					dbglog("[Menu] chrome param=%.3f outside [%.1f..%.1f], clamping",
						*v, chromeRanges[i].lo, chromeRanges[i].hi);
				*v = (*v < chromeRanges[i].lo) ? chromeRanges[i].lo : chromeRanges[i].hi;
			}
		}
	}

	// Tonemap exposure window — MUST match main_config.cpp's
	// clampTonemapExposureRanges: Min [-0.5..0.5], Max [-0.5..1.0]; Min <= Max
	// is enforced by pinning min = max. (Negative bounds are legal for
	// deliberate darkening; the old Max [0.2..4.0] and curve +/-0.35 here
	// disagreed with the load/save clamp and skygfx.h's documented ranges.)
	if(config->tonemapMinExposure < -0.5f || config->tonemapMinExposure > 0.5f){
		if(dbglog_throttle("tmin_clamp"))
			dbglog("[Menu] tonemapMinExposure=%.3f outside [-0.5..0.5], clamping", config->tonemapMinExposure);
		config->tonemapMinExposure = (config->tonemapMinExposure < -0.5f) ? -0.5f : 0.5f;
	}
	if(config->tonemapMaxExposure < -0.5f || config->tonemapMaxExposure > 1.0f){
		if(dbglog_throttle("tmax_clamp"))
			dbglog("[Menu] tonemapMaxExposure=%.3f outside [-0.5..1.0], clamping", config->tonemapMaxExposure);
		config->tonemapMaxExposure = (config->tonemapMaxExposure < -0.5f) ? -0.5f : 1.0f;
	}
	if(config->tonemapMinExposure > config->tonemapMaxExposure){
		if(dbglog_throttle("texp_order"))
			dbglog("[Menu] tonemapMin>Max (%.3f > %.3f), pinning min = max",
				config->tonemapMinExposure, config->tonemapMaxExposure);
		config->tonemapMinExposure = config->tonemapMaxExposure;
	}
	if(config->tonemapCurveLows < -1.0f || config->tonemapCurveLows > 1.0f){
		if(dbglog_throttle("tclow_clamp"))
			dbglog("[Menu] tonemapCurveLows=%.3f outside [-1..1], clamping", config->tonemapCurveLows);
		config->tonemapCurveLows = (config->tonemapCurveLows < -1.0f) ? -1.0f : 1.0f;
	}
	if(config->tonemapCurveHighs < -1.0f || config->tonemapCurveHighs > 1.0f){
		if(dbglog_throttle("tchig_clamp"))
			dbglog("[Menu] tonemapCurveHighs=%.3f outside [-1..1], clamping", config->tonemapCurveHighs);
		config->tonemapCurveHighs = (config->tonemapCurveHighs < -1.0f) ? -1.0f : 1.0f;
	}
	if(config->tonemapCurveMid < 0.0f || config->tonemapCurveMid > 1.0f){
		if(dbglog_throttle("tcmid_clamp"))
			dbglog("[Menu] tonemapCurveMid=%.3f outside [0..1], clamping", config->tonemapCurveMid);
		config->tonemapCurveMid = (config->tonemapCurveMid < 0.0f) ? 0.0f : 1.0f;
	}
}

// ============================================================
// EFFECTIVE-VALUE SUMMARY
//   The rows below are the stored values. These lines explain what the
//   renderer actually resolves them to when a runtime writer (PBR filter
//   lock, mode manager, IV family sync, preset) disagrees with the raw
//   Config field.
// ============================================================
static const char *
PipeName(int v)
{
	return (v >= 0 && v < NUMPIPELINES) ? s_pipeNames[v] : "?";
}

static const char *
BuildName(int v)
{
	return (v >= 0 && v < NUMBUILDINGPIPES) ? s_buildNames[v] : "?";
}

static const char *
VehName(int v)
{
	return (v >= 0 && v < NUMCARPIPES) ? s_vehNames[v] : "?";
}

static const char *
FilterName(int v)
{
	return (v >= 0 && v <= COLORFILTER_MODERN) ? s_cfNames[v] : "?";
}

static const char *
WaterName(int v)
{
	return (v >= 0 && v < 3) ? s_waterSty[v] : "?";
}

static const char *
PresetName(int v)
{
	return (v >= 0 && v < NUM_PRESETS && presetNames[v]) ? presetNames[v] : "Custom";
}

// Append one summary line to out (newline-separated), bounded + NUL-safe.
static int
AppendEffLine(char* out, int outSize, int used, const char* line)
{
	if(!out || outSize <= 0 || !line) return used;
	if(used < 0) used = 0;
	if(used >= outSize - 1) return used;
	if(used > 0) out[used++] = '\n';
	int add = (int)strlen(line);
	if(used + add > outSize - 1) add = outSize - 1 - used;
	if(add > 0) memcpy(out + used, line, (size_t)add);
	used += add;
	out[used] = '\0';
	return used;
}

// A7 (ch 78 step 1): pure summary text builder shared by the ImGui pane and
// the native Effective page. Writes newline-separated lines identical to the
// original ImGui::TextDisabled lines (same formats, same conditionals,
// including the PBR filter override and stored-preset wording). Returns the
// number of logical lines written; 0 on bad args. Null config writes the
// single line "Settings unavailable".
int
MenuBuildEffectiveSummary(char* out, int outSize)
{
	if(!out || outSize <= 0) return 0;
	out[0] = '\0';
	if(!config){
		strncpy(out, "Settings unavailable", (size_t)outSize - 1);
		out[outSize - 1] = '\0';
		return 1;
	}
	int used = 0, lines = 0;
	char tmp[256];
	int derivedFilter = (config->pipeline == PIPELINE_PBR || config->buildingPipe == BUILDING_PBR)
		? COLORFILTER_MODERN : config->colorFilter;
	snprintf(tmp, sizeof(tmp), "Effective: pipeline=%s | building=%s | vehicle=%s | filter=%s | water=%s",
		PipeName(config->pipeline), BuildName(config->buildingPipe), VehName(config->vehiclePipe),
		FilterName(derivedFilter), WaterName(config->waterStyle));
	tmp[sizeof(tmp) - 1] = '\0';
	used = AppendEffLine(out, outSize, used, tmp);
	lines++;
	if((config->pipeline == PIPELINE_PBR || config->buildingPipe == BUILDING_PBR) &&
	   config->colorFilter != COLORFILTER_MODERN){
		used = AppendEffLine(out, outSize, used,
			"  Colour filter: PBR forces Modern (stored value is overridden every frame).");
		lines++;
	}
	if(config->preset != PRESET_CUSTOM){
		snprintf(tmp, sizeof(tmp), "  Stored gamePreset: %s (%d). Presets are applied at load / by the Presets list;"
			" they do not continuously override the controls below.", PresetName(config->preset), config->preset);
		tmp[sizeof(tmp) - 1] = '\0';
		used = AppendEffLine(out, outSize, used, tmp);
		lines++;
	}
	snprintf(tmp, sizeof(tmp), "  Colour filter pass: %s | Pipe chain: %s (reflection %s) | grade=%d",
		config->colorFilterEnable ? "on" : "bypassed",
		config->pipeChainEnable ? "on" : "off",
		config->pipeChainReflEnable ? "on" : "off",
		(int)config->ivGradeEnable);
	tmp[sizeof(tmp) - 1] = '\0';
	used = AppendEffLine(out, outSize, used, tmp);
	lines++;
	if(config->pipelineOverride >= 0){
		snprintf(tmp, sizeof(tmp), "  pipelineOverride=%d is active; pipeline is re-derived from the pipes after every edit.",
			config->pipelineOverride);
		tmp[sizeof(tmp) - 1] = '\0';
		used = AppendEffLine(out, outSize, used, tmp);
		lines++;
	}
	{
		const char *preset = (config->uiPreset[0] == 'V' || config->uiPreset[0] == 'v')
			? "GTA V (V)" : "San Andreas (SA)";
		snprintf(tmp, sizeof(tmp), "  UI look: %s (customSkinning=%d, ui_preset=\"%s\")",
			preset, config->customSkinning, config->uiPreset);
		tmp[sizeof(tmp) - 1] = '\0';
		used = AppendEffLine(out, outSize, used, tmp);
		lines++;
	}
	out[(outSize > 0) ? outSize - 1 : 0] = '\0';
	return lines;
}

void
DrawEffectiveSummary(void)
{
	if(!config){
		if(dbglog_throttle("menu_eff_noconfig"))
			dbglog("[Menu] DrawEffectiveSummary skipped: config is null");
		return;
	}
	char buf[1024];
	buf[0] = '\0';
	if(MenuBuildEffectiveSummary(buf, (int)sizeof(buf)) <= 0)
		return;
	const char* p = buf;
	while(*p){
		const char* e = p;
		while(*e && *e != '\n') e++;
		int len = (int)(e - p);
		char line[320];
		if(len > (int)sizeof(line) - 1) len = (int)sizeof(line) - 1;
		if(len > 0) memcpy(line, p, (size_t)len);
		line[len] = '\0';
		ImGui::TextDisabled("%s", line);
		p = (*e == '\n') ? e + 1 : e;
	}
}

// ============================================================
// INI CLIPBOARD + SAVE COVERAGE
//   saveConfigTo already writes the Config keys. A handful of menu-editable
//   keys live outside Config (waterFresnelSplit, cloud sub-fix fields) or are
//   startup-only globals. The menu writes those back on Save INI / Save as
//   New Config.
// ============================================================
// saveConfigTo() omits these keys: either they live outside Config
// (waterFresnelSplit / cloud sub-fix fields) or they are startup globals read by
// main.cpp's patch installers. Write them next to the normal save so the
// menu's Save buttons cover what the menu can edit.
void
MenuWriteMissingIniKeys(const char *path)
{
	if(!path || !path[0] || !config){
		if(dbglog_throttle("menu_ini_missing_skip"))
			dbglog("[Menu] MenuWriteMissingIniKeys skipped: %s",
				(!path || !path[0]) ? "empty path" : "config is null");
		return;
	}
	if(GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES){
		if(dbglog_throttle("menu_ini_missing_skip"))
			dbglog("[Menu] MenuWriteMissingIniKeys skipped: %s absent (saveConfigTo failed?)", path);
		return;	// saveConfigTo failed / file absent: never create a partial INI here
	}
	WritePrivateProfileStringA("SkyGfx", "waterFresnelSplit",
		std::to_string(g_waterFresnelSplit).c_str(), path);
	// Cloud system (unified 2026-12-31): master + style (+ blend). Fix-nodes baked in.
	WritePrivateProfileStringA("SkyGfx", "cloudsEnable", config->cloudsEnable ? "1" : "0", path);
	{
		static const char *csNames[] = { "vanilla", "skygfx", "blend" };
		int csi = config->cloudStyle; if(csi < 0 || csi > 2) csi = 1;
		WritePrivateProfileStringA("SkyGfx", "cloudStyle", csNames[csi], path);
	}
	WritePrivateProfileStringA("SkyGfx", "cloudBlend", std::to_string(config->cloudBlend).c_str(), path);
	char tmp[32];
	snprintf(tmp, sizeof(tmp), "0x%X", (unsigned)config->keys[0]);
	WritePrivateProfileStringA("SkyGfx", "keySwitch", tmp, path);
	snprintf(tmp, sizeof(tmp), "0x%X", (unsigned)config->keys[1]);
	WritePrivateProfileStringA("SkyGfx", "keyReload", tmp, path);
	WritePrivateProfileStringA("SkyGfx", "disableClouds", disableClouds ? "1" : "0", path);
	WritePrivateProfileStringA("SkyGfx", "disableGamma", disableGamma ? "1" : "0", path);
	WritePrivateProfileStringA("SkyGfx", "fixPcCarLight", fixPcCarLight ? "1" : "0", path);
	WritePrivateProfileStringA("SkyGfx", "privateHooks", privateHooks ? "1" : "0", path);
	WritePrivateProfileStringA("SkyGfx", "forceWindShader", forceWindShader ? "1" : "0", path);
	WritePrivateProfileStringA("SkyGfx", "transparentLockon", std::to_string(transparentLockon).c_str(), path);
	WritePrivateProfileStringA("SkyGfx", "fixShadows", std::to_string(fixShadows).c_str(), path);
	WritePrivateProfileStringA("SkyGfx", "explicitBuildingPipe", std::to_string(explicitBuildingPipe_tmp).c_str(), path);
	// Diagnostics rows: diagLevel is parsed by readIniFile but saveConfigTo
	// omits it (menu edits would otherwise revert on reload); debugOverlay
	// is read once by the overlay's own init and has no Config field.
	WritePrivateProfileStringA("SkyGfx", "diagLevel", std::to_string(config->diagLevel).c_str(), path);
	WritePrivateProfileStringA("SkyGfx", "debugOverlay", s_ovEnabled ? "1" : "0", path);
	if(dbglog_throttle("menu_ini_extra"))
		dbglog("[Menu] save: wrote menu-only INI keys to %s", path);
}

static void
DrawLiveDiagnostics(void)
{
	if(!DrawGlassCollapsingHeader("Live diagnostics (read-only)", true))
		return;
	DrawAccentSeparator();
	if(!config){
		ImGui::TextDisabled("config pointer is null");
		return;
	}

	DrawEffectiveSummary();
	DrawAccentSeparator();
	ImGui::TextUnformatted("Subsystem state");
	ImGui::TextDisabled("pipeline=%d buildingPipe=%d vehiclePipe=%d colorFilter=%d (effective %d) colorFilterEnable=%d",
		config->pipeline, config->buildingPipe, config->vehiclePipe, config->colorFilter,
		(config->pipeline == PIPELINE_PBR || config->buildingPipe == BUILDING_PBR)
			? COLORFILTER_MODERN : config->colorFilter,
		(int)config->colorFilterEnable);
	ImGui::TextDisabled("modeManager=%d | grade=%d | preset=%d | configs=%d current=%d",
		(int)ModeManager_GetMode(), (int)config->ivGradeEnable, config->preset, numConfigs, currentConfig);
	ImGui::TextDisabled("state: texAlphaClassify=%d stateBaseline=%d defaultCbHygiene=%d cloud: enable=%d style=%d blend=%.2f",
		config->texAlphaClassify, config->stateBaselineEnable, config->defaultCbShaderHygiene,
		config->cloudsEnable, config->cloudStyle, config->cloudBlend);
	ImGui::TextDisabled("coronaZtest=%d | sunGlare key=%d (capable=%d) | neonDrops capable=%d",
		config->coronaZtest, (int)config->doglare, iCanHasSunGlare ? 1 : 0,
		iCanHasNeoDrops ? 1 : 0);
	ImGui::TextDisabled("pipeChain: enable=%d reflection=%d intensity=%.3f | pipeChainReflEnable is the postfx kill-switch",
		(int)config->pipeChainEnable, config->pipeChainReflEnable, config->pipeChainIntensity);
	ImGui::TextDisabled("normalMap: enable=%d intensity=%.3f playerOnly=%d plugin=%d",
		(int)config->normalMapEnable, config->normalMapIntensity,
		(int)config->normalMapPlayerOnly, gHasExternalNormalMapPlugin ? 1 : 0);
	ImGui::TextDisabled("normalBuffer: enable=%d tex=%p | velocity=%d intzTex=%p",
		(int)config->normalBufferEnable, (void*)g_normalBufferTex,
		(int)config->velocityBufferEnable, (void*)g_intzTex);
	ImGui::TextDisabled("water: pipe=%d parallaxActive=%d style=%s quality=%d useTimecycle=%d fresnelSplit=%d",
		(int)config->waterParallaxEnable, g_waterParallaxActive ? 1 : 0,
		WaterName(config->waterStyle), config->waterQuality,
		(int)config->waterUseTimecycle, g_waterFresnelSplit);
	ImGui::TextDisabled("forwardPlus: enable=%d debug=%d fallback(INI)=%d | lights=%d gpu=%d",
		(int)config->forwardPlusEnable, (int)config->forwardPlusDebug,
		ReadCurrentIniInt("forwardPlusFallback", 1), g_fpNumLights, g_fpGpuLightCount);
	{
		char fpLine[320];
		ForwardPlus_StatsText(fpLine, sizeof(fpLine));
		ImGui::TextDisabled("%s", fpLine);
	}
	ImGui::TextDisabled("profiler: enable=%d gpuTimers=%d | envmap reflectionTex=%p size=%d",
		(int)g_pfEnable, (int)g_pfGpuTimers, (void*)reflectionTex, config->envMapSize);
	ImGui::TextDisabled("INI: %s",
		CurrentIniPathString().c_str());
	ImGui::TextDisabled("d3d9device=%p | iblTex=%p | intzSurf=%p",
		(void*)d3d9device, (void*)g_iblTex, (void*)g_intzSurf);

	float ms = 0.0f, mn = 0.0f, avg = 0.0f, mx = 0.0f;
	long long draws = 0, verts = 0, tris = 0;
	int psBinds = 0, vsBinds = 0;
	PfFrameInfo(&ms, &mn, &avg, &mx, &draws, &verts, &tris, &psBinds, &vsBinds);
	ImGui::TextDisabled("frame %.3f ms (min %.3f avg %.3f max %.3f) draws=%lld verts=%lld tris=%lld psBinds=%d vsBinds=%d",
		ms, mn, avg, mx, draws, verts, tris, psBinds, vsBinds);

	static char notes[8*80];
	PfNotesSnapshot(notes, sizeof(notes));
	ImGui::TextDisabled("Profiler notes (newest first): %s", notes[0] ? notes : "(none)");
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("PfNote ring from src/render/profiler.cpp. Use it as the nearest\n"
			"thing to a last-log-tag feed; the full dbglog file is skygfx_dbg.log.");
}

static void
DrawAllSettingsTab(void)
{
	std::vector<SettingRow> &rows = GetCoverageRows();
	int shown = 0, ungrouped = 0, groups = 0;
	const char *prevGroup = NULL;
	for(size_t i = 0; i < rows.size(); i++){
		if(RowMatches(rows[i], s_settingFilter))
			shown++;
		if(rows[i].grp && strcmp(rows[i].grp, "Other") == 0)
			ungrouped++;
		if(rows[i].grp && (!prevGroup || strcmp(prevGroup, rows[i].grp) != 0)){
			groups++;
			prevGroup = rows[i].grp;
		}
	}
	DrawGlassHeader("All settings", ImVec2(0.0f, 28.0f));
	ImGui::TextDisabled("%d unique keys across %d subsystem groups. %d shown with the current filter.",
		(int)rows.size(), groups, shown);
	ImGui::TextDisabled("Every row is the same control as its home tab; reset uses the readIniFile default.");
	if(ungrouped)
		ImGui::TextDisabled("%d key(s) have no subsystem group yet (listed under Other).", ungrouped);
	DrawAccentSeparator();
	ImGui::BeginChild("coverageRows", ImVec2(0, 0));
	DrawRowsFrom(rows, "All Settings", s_settingFilter);
	ImGui::EndChild();
}

// ============================================================
// CUSTOM PANE WRAPPERS - the sections whose body is not a plain
// DrawRowsForTab call. Each draws its own glass title band, so the
// master-detail dispatcher (DrawUnifiedDebugMenu) only switches on the
// registry entry. The old measured top tab strip (kTopTabs /
// BeginTopTabStrip / TopTabItem) is gone with the strip itself: every
// former top-level tab is now a MenuSection in s_menuSections.
// ============================================================

// Presets pane: the five pipeline presets (pipe combos reachable).
// INI Keys pane: full inventory, greys included, filterable.
static void
DrawReferencePane(void)
{
	DrawGlassHeader("INI keys", ImVec2(0.0f, 28.0f));
	DrawAccentSeparator();
	DrawReferenceTab();
}

// ============================================================
// ImGui tool pane bodies + 7-tab strip/detail dispatcher (view layer)
// ============================================================
void
ImGuiTool_DrawInfo(void)
{
	if(DrawGlassCollapsingHeader("All settings", true))
		DrawAllSettingsTab();
	if(DrawGlassCollapsingHeader("INI keys", true))
		DrawReferencePane();
}

void
ImGuiTool_DrawDiagnostics(void)
{
	DrawLiveDiagnostics();
}

void
ImGuiMenu_DrawTabs(void)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	// GTA V-style full-screen settings ("More >" in Advanced): submitted
	// FIRST so its root window lands at the display front and paints over
	// the tab strip / nav / pane built below this frame. It only draws while
	// s_moreOpen is set; Back / ESC clears the flag and hands focus back.
	if(s_moreOpen)
		DrawMoreSettingsMenu();
	ImGuiTab_EnsureState();
	ImDrawList *dl = ImGui::GetWindowDrawList();
	if(dl == NULL)
		return;
	const ImVec4 activeCol(1.0f, 249.0f / 255.0f, 203.0f / 255.0f, 1.0f);
	const ImVec4 idleCol(204.0f / 255.0f, 194.0f / 255.0f, 245.0f / 255.0f, 0.72f);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));
	for(int t = 0; t < kImGuiTabCount; t++){
		const char *nm = ImGuiMenu_TabName(t);
		char id[64];
		snprintf(id, sizeof(id), "%s##imguitab_%d", nm, t);
		const bool active = (t == s_imGuiTab);
		// Explicit label-width hit box. Selectable() with size.x == 0 fills
		// the remaining work rect (1.92 "fill horizontal space"), so the
		// FIRST tab's rect covered the whole strip: every hover/click in the
		// strip landed on tab 0 and only Q/E + L1/R1 could move off it.
		// Width == the rendered label keeps the row layout identical
		// (ItemSize already advanced by label width before) and gives each
		// tab its own rect; Selectable's half-item-spacing pad keeps the
		// 4 px gaps - neighbours touch at the gap midpoint, never overlap.
		// (w > 1 guard: a zero width would fall back to the spanning box.)
		const float w = ImGui::CalcTextSize(nm).x;
		const ImVec2 sz(w > 1.0f ? w : 1.0f, 26.0f);
		ImGui::PushStyleColor(ImGuiCol_Text, active ? activeCol : idleCol);
		if(ImGui::Selectable(id, active, ImGuiSelectableFlags_None, sz)){
			int sel = s_imGuiTabSel[t];
			const int cnt = ImGuiTab_MemberCount(t);
			if(sel < 0 || sel >= cnt)
				sel = 0;
			ImGuiTab_ApplyMember(t, sel);
		}
		if(ImGui::IsItemHovered())
			ImGui::SetTooltip("Switch tab: click a tab, or Q / E or L1 / R1");
		ImGui::PopStyleColor();
		if(active){
			const ImVec2 rmin = ImGui::GetItemRectMin();
			const ImVec2 rmax = ImGui::GetItemRectMax();
			const float x0 = rmin.x + 6.0f;
			const float x1 = rmax.x - 6.0f;
			const float y = rmax.y - 2.0f;
			const float seg = (x1 > x0) ? (x1 - x0) / 3.0f : 0.0f;
			if(seg > 0.0f){
				dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + seg, y + 2.0f), IM_COL32(255, 178, 198, 255));
				dl->AddRectFilled(ImVec2(x0 + seg, y), ImVec2(x0 + 2.0f * seg, y + 2.0f), IM_COL32(255, 140, 112, 255));
				dl->AddRectFilled(ImVec2(x0 + 2.0f * seg, y), ImVec2(x1, y + 2.0f), IM_COL32(255, 145, 77, 255));
			}
		}
		if(t + 1 < kImGuiTabCount)
			ImGui::SameLine();
	}
	ImGui::PopStyleVar();
	ImGui::PopStyleVar();
	DrawAccentSeparator();
}

// U6 (P4): wrap-around tab cycling for the active top tab strip. Bounded
// (at most kImGuiTabCount probes); skips a tab with no members; restores the
// tab's last selected member (clamped to 0) via ImGuiTab_ApplyMember, which
// keeps s_activeSection/s_imGuiToolId coherent with the nav and pane draw.
void
ImGuiMenu_TabCycle(int delta)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	if(delta == 0)
		return;
	ImGuiTab_EnsureState();
	int t = s_imGuiTab;
	if(t < 0 || t >= kImGuiTabCount)
		t = 0;
	const int step = (delta > 0) ? 1 : -1;
	for(int tries = 0; tries < kImGuiTabCount; tries++){
		t += step;
		if(t < 0) t = kImGuiTabCount - 1;
		if(t >= kImGuiTabCount) t = 0;
		const int cnt = ImGuiTab_MemberCount(t);
		if(cnt <= 0)
			continue;
		int sel = s_imGuiTabSel[t];
		if(sel < 0 || sel >= cnt)
			sel = 0;
		ImGuiTab_ApplyMember(t, sel);
		return;
	}
}

// ============================================================
// BOTTOM ACTION BAR — the controlled Save button, always on screen.
// The pane bodies are drawn inside a negative-height child (avail minus
// this strip) so the bar occupies real layout space: it never scrolls
// away, never overlaps the row list, and ImGuiMenu_DrawSaveButton() runs
// once per WINDOW per frame: this footer (main window) and the full-screen
// More menu's footer (overlay window) each own their copy. Two copies are
// safe because ImGui IDs are per-window (no shared-ID double-fire) and the
// overlay covers the main window, so only one is ever visible/hit-testable
// in a frame — the old header and System-tools copies that shared IDs in
// the SAME window are still gone.
// ============================================================
static float
ImGuiMenu_FooterHeight(void)
{
	return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
}

static void
DrawPaneFooter(void)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	DrawAccentSeparator();
	ImGuiMenu_DrawSaveButton();
}

void
ImGuiMenu_DrawActivePane(void)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	ImGuiTab_EnsureState();
	// [IniWatch] live INI hot-reload probe (>=2 s throttle, mtime-triggered;
	// implemented in main_config.cpp). Once per menu frame, before any widget.
	ConfigIniWatch_Tick();

	const float footH = ImGuiMenu_FooterHeight();
	if(s_imGuiToolId){
		const ImGuiToolDef *tool = ImGuiTool_Find(s_imGuiToolId);
		if(tool){
			ImGui::BeginChild("##toolbody", ImVec2(0.0f, -footH));
			DrawGlassHeader(tool->title ? tool->title : tool->id, ImVec2(0.0f, 28.0f));
			DrawAccentSeparator();
			if(tool->desc && tool->desc[0]){
				ImGui::TextDisabled("%s", tool->desc);
				DrawAccentSeparator();
			}
			// System tools: controlled Save lives in the pane footer only
			// (one button per frame - a second copy here would share its ID
			// in the same window and double-fire on click).
			if(tool->id && strcmp(tool->id, "System tools") == 0){
				if(!config){
					ImGui::TextDisabled("Settings unavailable");
				}else{
					if(ImGui::Button("Reload settings")){
						PfNote("reload INI");
						reloadAllInis();
					}
					if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
						ImGui::SetTooltip("Discards unsaved edits and reloads the INI files.");
					ImGui::SameLine();
					if(ImGui::Button("Apply to engine")){
						PfNote("apply to engine");
						resetValues();
					}
					if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
						ImGui::SetTooltip("Pushes the values currently in the menu into the engine's cached copies.\nThis does not reset anything to defaults - use Reset defaults for that.");
					ImGui::Spacing();
					ImGui::TextDisabled("Save writes the active profile. Custom configs live under SYSTEM -> Custom configs.");
				}
			}else if(tool->draw)
				tool->draw();
			ImGui::EndChild();	// ##toolbody
			DrawPaneFooter();
			return;
		}
		s_imGuiToolId = NULL;
	}
	if(s_activeSection < 0 || s_activeSection >= kSectionCount)
		s_activeSection = 0;
	const MenuSection &s = s_menuSections[s_activeSection];
	ImGui::BeginChild("##secwrap", ImVec2(0.0f, -footH));
	if(s.drawFn)
		s.drawFn();
	else
		DrawSectionPane(s);
	ImGui::EndChild();	// ##secwrap
	DrawPaneFooter();
}

// ============================================================
// GTA V-STYLE FULL-SCREEN SETTINGS MENU  ("More >" at the end of Advanced)
//
// Layout follows the GTA V / GTA VI pause-menu settings screen (research +
// sources: docs/reports/menu-parity-gtav.md):
//   header : SETTINGS title band (drawn full-width, accent rail)
//   LEFT   : category list - the SAME 7 MenuNav names the main tab strip,
//            the native root and GTA SA's own Display/Graphics/Advanced
//            screens use. GTA V treatment: accent-yellow label, highlighted
//            band (Selectable's Header colour) + 3px accent rail.
//   RIGHT  : the selected category's sections as glass bands (label +
//            ON/OFF pill + description), each followed by its rows through
//            the exact same row path as the master-detail pane
//            (DrawRowsForTab + the audit backfill): one scrolling pane,
//            group headers per (tab, grp), identical write paths.
//   footer : the shared Save bar ([CfgSave] button) + Back - GTA V's bottom
//            button row. Back / ESC returns to the main menu; nothing here
//            closes the overlay window itself.
//
// State: s_moreOpen / s_moreCat (set by the "More >" button, cleared by
// Back/ESC/frame-gap guard) - session-only, same class of state as
// s_imGuiTab above. Drawn from ImGuiMenu_DrawTabs() while the flag is set:
// Begin() for a separate ROOT window inside another window's Begin/End is
// legal (imgui.cpp Begin() latches ParentWindow only for child/popup/tooltip
// flags), and a root window lives at the back of g.Windows = display front,
// so the overlay paints over the main menu; taking focus on the appearing
// frame keeps it there for keyboard/nav. The main menu keeps building
// behind it, so ClampMenuRanges / ConfigIniWatch_Tick / derivePipeline
// and the bottom Save bar behaviour are untouched.
// ============================================================
static void
MoreMenuClose(void)
{
	if(!s_moreOpen)
		return;
	s_moreOpen = false;
	// Hand keyboard + display focus back to the main window: FocusWindow
	// re-sorts g.Windows so "Graphics" renders last (on top) this very frame,
	// so the overlay's already-built draw list cannot flicker above it.
	ImGui::SetWindowFocus("Graphics");
}

static void
DrawMoreSettingsMenu(void)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	// Frame-gap guard: while the overlay menu is closed no frames are built
	// for it, but any other ImGui frame (e.g. the debug overlay) keeps
	// advancing GetFrameCount(). A gap therefore means the menu was closed
	// and reopened with s_moreOpen still set - land on the main menu instead
	// of a stale overlay. (-1 = the overlay has never been drawn: the FIRST
	// open must never trip the guard, its delta is meaningless. When nothing
	// else draws frames the reopen is gapless and the overlay persists; Back
	// is always one press away.)
	static int s_moreLastFrame = -1;
	const int fc = ImGui::GetFrameCount();
	if(s_moreLastFrame >= 0 && s_moreOpen && fc - s_moreLastFrame > 15)
		MoreMenuClose();
	s_moreLastFrame = fc;
	if(!s_moreOpen)
		return;

	const ImVec2 disp = ImGui::GetIO().DisplaySize;
	// Opaque copy of the theme window background: the main menu window is
	// still built behind this overlay, so the usual 0.97-alpha WindowBg would
	// let it bleed through.
	ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
	bg.w = 1.0f;
	ImGui::PushStyleColor(ImGuiCol_WindowBg, bg);
	// Square corners: a rounded WindowBg would reveal the main menu window
	// at the four screen corners of a full-bleed overlay.
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(disp.x > 320.0f ? disp.x : 320.0f,
		disp.y > 240.0f ? disp.y : 240.0f), ImGuiCond_Always);
	const ImGuiWindowFlags kMoreFlags =
		ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar;
	if(!ImGui::Begin("SkyGfxSettingsOverlay", NULL, kMoreFlags)){
		ImGui::End();
		ImGui::PopStyleColor();
		ImGui::PopStyleVar();
		return;
	}
	// Keyboard / ESC routing starts on the opening frame. Focus is taken
	// ONCE (never per frame: a per-frame steal would close combo popups
	// opened inside this window).
	if(ImGui::IsWindowAppearing())
		ImGui::SetWindowFocus();
	// ESC = Back - but never while a row-reset / combo popup is open.
	if(ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
	   !ImGui::IsPopupOpen(NULL, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
		MoreMenuClose();

	// --- header band (GTA V: menu title across the top) ---------------
	DrawGlassHeader("SETTINGS", ImVec2(0.0f, 30.0f));
	DrawAccentSeparator();

	const float footH = ImGuiMenu_FooterHeight();
	if(s_moreCat < 0 || s_moreCat >= MenuNav_CategoryCount())
		s_moreCat = 0;

	// LEFT: category list. Adaptive width so 640x448 keeps a usable detail
	// pane (same rule as DrawSectionNav's nav column).
	float catW = 240.0f;
	if(disp.x < 760.0f)
		catW = disp.x * 0.30f;
	if(catW < 132.0f)
		catW = 132.0f;

	ImGui::BeginChild("MoreCats", ImVec2(catW, -footH), ImGuiChildFlags_Borders);
	{
		const DmPalette &p = g_dmPalette;
		const ImVec4 selCol(1.0f, 249.0f / 255.0f, 203.0f / 255.0f, 1.0f);
		const ImVec4 idleCol(204.0f / 255.0f, 194.0f / 255.0f, 245.0f / 255.0f, 0.72f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
			ImVec2(ImGui::GetStyle().FramePadding.x, ImGui::GetStyle().FramePadding.y + 3.0f));
		const int catCnt = MenuNav_CategoryCount();
		for(int c = 0; c < catCnt; c++){
			const char *nm = MenuNav_CategoryName(c);
			if(!nm)
				continue;
			const bool sel = (c == s_moreCat);
			char lbl[64];
			snprintf(lbl, sizeof(lbl), "%s###morecat_%d", nm, c);
			ImGui::PushStyleColor(ImGuiCol_Text, sel ? selCol : idleCol);
			if(ImGui::Selectable(lbl, sel, 0, ImVec2(0.0f, 26.0f)))
				s_moreCat = c;
			ImGui::PopStyleColor();
			if(sel){
				// GTA V selected-row treatment: 3px accent rail on the left
				// edge (drawn after the Selectable so it sits above its
				// frame; the label starts past the rail, never covered).
				ImDrawList *dl = ImGui::GetWindowDrawList();
				const ImVec2 a = ImGui::GetItemRectMin();
				const ImVec2 b = ImGui::GetItemRectMax();
				dl->AddRectFilled(ImVec2(a.x, a.y + 3.0f), ImVec2(a.x + 3.0f, b.y - 3.0f),
					DmColU32(p.accent, 1.0f), 1.5f);
			}
		}
		ImGui::PopStyleVar();
	}
	ImGui::EndChild();

	// RIGHT: the selected category's sections - one glass band per section
	// (label + ON/OFF pill + description) then that section's rows. Custom
	// pane extras (Radiosity preset button, lighting stats, noise regen, the
	// More button itself) stay in the main menu: this pane renders the ROW
	// registry only, so nothing here can recurse into another overlay.
	ImGui::SameLine();
	ImGui::BeginChild("MoreDetail", ImVec2(0.0f, -footH), ImGuiChildFlags_Borders);
	{
		const char *catName = MenuNav_CategoryName(s_moreCat);
		char title[96];
		snprintf(title, sizeof(title), "%s", catName ? catName : "SETTINGS");
		// Category page title (GTA V heads the right pane with the category).
		DrawGlassHeader(title, ImVec2(0.0f, 28.0f));
		ImGui::TextDisabled("%d section(s) - the same rows, controls and Save as the main menu.",
			MenuNav_CategorySectionCount(s_moreCat));
		DrawAccentSeparator();

		const int secCnt = MenuNav_CategorySectionCount(s_moreCat);
		for(int m = 0; m < secCnt; m++){
			const int si = MenuNav_CategorySectionIndex(s_moreCat, m);
			if(si < 0 || si >= kSectionCount)
				continue;
			const MenuSection &s = s_menuSections[si];
			DrawGlassHeader(s.label ? s.label : "?", ImVec2(0.0f, 24.0f));
			// Colour-coded ON/OFF pill, same vocabulary as the section nav.
			if(s.sw >= 0)
				DrawOnOffPill(EffectSwitchOn(s.sw), ImGui::GetItemRectMax().x - 8.0f);
			if(s.desc && s.desc[0])
				ImGui::TextDisabled("%s", s.desc);
			DrawAccentSeparator();
			DrawRowsForTab(s.id, s_settingFilter);
			DrawBackfillForTab(s.id, s_settingFilter);	// audit backfill rows
			ImGui::Spacing();
		}
	}
	ImGui::EndChild();

	// --- footer: the shared Save bar + Back (GTA V bottom button row) --
	DrawAccentSeparator();
	ImGuiMenu_DrawSaveButton();
	ImGui::SameLine();
	if(ImGui::Button("Back"))
		MoreMenuClose();
	if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip(
			"Return to the main GRAPHICS menu (ESC does the same).\n"
			"Save writes the active INI - the rows here and there are one\n"
			"registry, so edits and the [CfgSave] / [IniWatch] flow are shared.");

	ImGui::End();
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();
}

