// menu_rows.cpp - part of the debug-menu family split.
// Core lives in debugmenu_ui.cpp; shared surface in menu_internal.h.
#include "menu_internal.h"

// Kinds whose control reads/writes through r.ptr. RK_NOISEQ, RK_INIINT and
// the read-only rows can be drawn with ptr == NULL; these cannot. Kind set is
// the shared MenuCore_RowIsNumericKind predicate.
static bool
RowNeedsLivePtr(const SettingRow &r)
{
	return MenuCore_RowIsNumericKind(r.kind);
}

// UI-look visibility gate (plan §2.2): MenuCore_RowHiddenBySkinGate is
// permissive today (ui_preset lives in UI Settings and is always accessible),
// so this returns false for every row. Kept as the single shared predicate
// with the native page (MenuCore_RowHiddenBySkinGate); if the gate is ever
// re-armed, both menus follow without a second copy of the rule.
// Null-safe, no heap, no config writes.
bool
RowHiddenByUiSkinGate(const SettingRow &r)
{
	return MenuCore_RowHiddenBySkinGate(r.key, config);
}

// The control half of a row (checkbox / slider / combo / greyed value).
// Shared by the wide inventory row and the compact main-pane row so both
// write the exact same variable through the exact same code path.
static bool
DrawRowControl(const SettingRow &r, float w)
{
	bool changed = false;

	if(!r.key){
		if(dbglog_throttle("menu_row_nokey"))
			dbglog("[Menu] row without INI key skipped (kind=%d)", (int)r.kind);
		ImGui::TextDisabled("(row has no INI key)");
		return false;
	}
	if(RowNeedsLivePtr(r) && !r.ptr){
		if(dbglog_throttle("menu_row_nullptr"))
			dbglog("[Menu] row %s has no live variable (kind=%d)", r.key, (int)r.kind);
		ImGui::TextDisabled("(no live variable)");
		return false;
	}
	char wid[96];
	snprintf(wid, sizeof(wid), "##ini_%s_%s", r.key, r.grp ? r.grp : "");

	switch(r.kind){
	case RK_BOOL:{
		// ImGui::Checkbox takes bool* — stage through a bool, store back the
		// int-sized RwBool (little-endian 0/1, same as readIniFile writes).
		bool t = (*(int*)r.ptr) != 0;
		if(ImGui::Checkbox(wid, &t)){
			*(int*)r.ptr = t ? 1 : 0;
			changed = true;
		}
		break;}
	case RK_BOOL8:{
		bool t = *(bool*)r.ptr;
		if(ImGui::Checkbox(wid, &t)){
			*(bool*)r.ptr = t;
			changed = true;
		}
		break;}
	case RK_MASK:{
		// One bit of an int bitmask (Config::ivGradeMask): base carries the
		// bit, the set/clear helper is the only writer.
		int *m = (int*)r.ptr;
		bool t = m && (*m & r.base) != 0;
		if(ImGui::Checkbox(wid, &t)){
			IvGradeMaskSet(r.base, t);
			changed = true;
		}
		break;}
	case RK_INT:{
		int t = *(int*)r.ptr;
		ImGui::SetNextItemWidth(w);
		if(ImGui::SliderInt(wid, &t, (int)r.lo, (int)r.hi)){
			*(int*)r.ptr = t;
			changed = true;
		}
		break;}
	case RK_FLOAT:{
		float t = *(float*)r.ptr;
		ImGui::SetNextItemWidth(w);
		if(ImGui::SliderFloat(wid, &t, r.lo, r.hi, "%.3f")){
			*(float*)r.ptr = t;
			changed = true;
		}
		break;}
	case RK_ENUM:{
		// Preset-driven combos: keep the choice in step with the live values
		// before drawing (a divergent preset shows as Custom).
		if(r.key && !strcmp(r.key, "reflectionStyle"))
			ReflectionStyleSyncChoice();
		if(r.key && !strcmp(r.key, "radiosityType"))
			RadiositySyncChoice();
		if(r.key && !strcmp(r.key, "ivGradePreset"))
			IvGradePresetSyncChoice();
		if(r.key && !strcmp(r.key, "waterPreset"))
			WaterPresetSyncChoice();
		int v = *(int*)r.ptr;
		int i = v - r.base;
		char preview[64];
		const char *nm = MenuCore_EnumNameAt(r.names, i);
		if(nm)
			snprintf(preview, sizeof(preview), "%s", nm);
		else
			snprintf(preview, sizeof(preview), "%d (out of list)", v);
		ImGui::SetNextItemWidth(w);
		if(ImGui::BeginCombo(wid, preview)){
			for(int k = 0; r.names && r.names[k]; k++){
				if(ImGui::Selectable(r.names[k], k == i)){
					if(r.base + k != v){
						*(int*)r.ptr = r.base + k;
						changed = true;
					}
				}
			}
			ImGui::EndCombo();
		}
		break;}
	case RK_NOISEQ:{
		int q = menuGetNoiseQuality();
		// q >= 3 all map to the 1024 px tile, so highlight that entry.
		// Negative values are not a legal setting; show them as invalid
		// instead of claiming 32 px (the old shown clamp did).
		int shown = (q >= 0 && q <= 3) ? q : (q > 3 ? 3 : -1);
		char preview[32];
		if(shown >= 0 && s_noise[shown])
			snprintf(preview, sizeof(preview), "%s", s_noise[shown]);
		else
			snprintf(preview, sizeof(preview), "invalid (q=%d)", q);
		ImGui::SetNextItemWidth(w);
		if(ImGui::BeginCombo(wid, preview)){
			for(int k = 0; k < 4; k++){
				if(!s_noise[k])
					continue;
				if(ImGui::Selectable(s_noise[k], k == shown) && q != k){
					menuSetNoiseQuality(k);
					changed = true;
				}
			}
			ImGui::EndCombo();
		}
		break;}
	case RK_STATIC:
	case RK_STATICF:{
		char b[32];
		RowValueStr(r, b, sizeof(b));
		ImGui::TextDisabled("%s", b);
		break;}
	case RK_STATICB:{
		char b[32];
		RowValueStr(r, b, sizeof(b));
		ImGui::TextDisabled("%s", b);
		break;}
	case RK_INIINT:{
		char b[48];
		RowValueStr(r, b, sizeof(b));
		ImGui::TextDisabled("%s", b);
		break;}
	case RK_NONE:
		ImGui::TextDisabled("(no live variable)");
		break;
	default:
		if(dbglog_throttle("menu_row_kind"))
			dbglog("[Menu] row %s has unknown kind %d", r.key, (int)r.kind);
		ImGui::TextDisabled("(unsupported row kind %d)", (int)r.kind);
		break;
	}
	return changed;
}

// Apply the row's onEdit hook + push config into the CPostEffects copies.
bool
FinishRowEdit(const SettingRow &r, bool changed)
{
	if(changed){
		// Preset-driven rows: an edit under an active preset flips its combo
		// to Custom and keeps the edit (see PresetChoice).
		if(r.reflField >= 0){
			if(r.reflField < (int)REFL_FIELD_COUNT)
				ReflectionFieldRowEdited((ReflectionField)r.reflField);
			else if(dbglog_throttle("menu_row_reflfield"))
				dbglog("[Menu] row %s reflField %d out of range",
				       r.key ? r.key : "?", r.reflField);
		}
		if(r.onEdit)
			r.onEdit();
		resetValues();	// config -> CPostEffects copy, same as refreshIni()
	}
	return changed;
}

// Tooltip shared by both row shapes: INI key, live value, effective/inactive
// state, and the note. The raw key is always visible here even when the label
// is the human-readable one.
static void
RowKeyTooltip(const SettingRow &r, bool grey, const char *effective,
              const char *overriddenWhy, const char *inactiveWhy,
              const char *warnWhy)
{
	if(!ImGui::IsItemHovered())
		return;
	char val[64];
	if(!r.key)
		snprintf(val, sizeof(val), "n/a");
	else if(RowNeedsLivePtr(r) && !r.ptr)
		snprintf(val, sizeof(val), "n/a (no live variable)");
	else
		RowValueStr(r, val, sizeof(val));
	char tip[1200];
	snprintf(tip, sizeof(tip), "INI key: [%s] %s\nLive value: %s\n",
		RowSection(r), r.key ? r.key : "?", val);
	char add[512];
	// Slider bounds for numeric rows: the same lo..hi the control clamps
	// to, so the tooltip documents the legal range without opening the INI.
	if(r.kind == RK_INT)
		snprintf(add, sizeof(add), "Range: %d .. %d\n", (int)r.lo, (int)r.hi);
	else if(r.kind == RK_FLOAT)
		snprintf(add, sizeof(add), "Range: %g .. %g\n", (double)r.lo, (double)r.hi);
	else
		add[0] = '\0';
	if(add[0])
		strncat(tip, add, sizeof(tip) - strlen(tip) - 1);
	if(effective && effective[0]){
		snprintf(add, sizeof(add), "In effect: %s\n", effective);
		strncat(tip, add, sizeof(tip) - strlen(tip) - 1);
	}
	// A row can be both overridden and currently bypassed (colorFilter
	// under PBR while the colour-filter pass is off), so report every
	// reason instead of stopping at the first one.
	if(overriddenWhy){
		snprintf(add, sizeof(add), "Overridden at runtime: %s\n", overriddenWhy);
		strncat(tip, add, sizeof(tip) - strlen(tip) - 1);
	}
	if(inactiveWhy){
		snprintf(add, sizeof(add), "Inactive: %s\n", inactiveWhy);
		strncat(tip, add, sizeof(tip) - strlen(tip) - 1);
	}
	if(warnWhy){
		snprintf(add, sizeof(add), "Warning: %s\n", warnWhy);
		strncat(tip, add, sizeof(tip) - strlen(tip) - 1);
	}
	if(r.note){
		snprintf(add, sizeof(add), "%s\n", r.note);
		strncat(tip, add, sizeof(tip) - strlen(tip) - 1);
	}
	float def = 0.0f;
	if(RowDefaultValue(r, &def)){
		char defStr[64];
		RowDefaultStr(r, def, defStr, sizeof(defStr));
		snprintf(add, sizeof(add), "Parser/fresh-install default: %s\n", defStr);
		strncat(tip, add, sizeof(tip) - strlen(tip) - 1);
	}
	if(grey)
		strncat(tip, "No live edit path (read-only/greyed).\n",
			sizeof(tip) - strlen(tip) - 1);
	else if((r.ptr || r.kind == RK_NOISEQ) && !overriddenWhy){
		if(RowDefaultValue(r, &def))
			strncat(tip, "Right-click the control to reset it to this default.",
				sizeof(tip) - strlen(tip) - 1);
	}
	ImGui::SetTooltip("%s", tip);
}

// The five post-processing keys added by the 2026-10 coverage pass. They
// keep a NEW pill until the next inventory refresh; everything else is
// considered established. Keep this list in sync with BuildSettingRows'
// "New post-effects" block rather than flagging the whole feature group.
static bool
RowIsNewKey(const char *key)
{
	if(!key)
		return false;
	static const char *const kNewKeys[] = {
		"dofEnable", "bloomEnable", "sunShaftsEnable", "fxaaEnable", "caIntensity", NULL
	};
	for(int i = 0; kNewKeys[i]; i++)
		if(strcmp(key, kNewKeys[i]) == 0)
			return true;
	return false;
}

// The active mode profile owns this row's INI key (r.key is the exact
// skygfx.ini name the manager matches - never the Config field name).
// MODE_NONE and MODE_CUSTOM own nothing, so no badge can appear for them.
static bool
RowModeOwned(const SettingRow &r)
{
	if(!r.key || ModeManager_GetMode() == MODE_NONE)
		return false;
	return ModeManager_IsOwnedKey(r.key);
}

// "<Alias> sets this when applied; your edit overrides it for this session."
static void
RowModeBadgeTip(const SettingRow &r, char *buf, int n)
{
	if(!buf || n <= 0)
		return;
	buf[0] = '\0';
	if(!RowModeOwned(r))
		return;
	snprintf(buf, n, "%s sets this when applied; your edit overrides it for this session.",
		ModeManager_GetAlias(ModeManager_GetMode()));
}

// Water-modes unification (step 2): amber lock marker for a row whose INI key
// feeds a WaterProfileField. Visible only while the override mask has that bit
// set - the INI value then pins the field on top of the waterStyle profile.
// Left-click clears the bit (the right-click menu offers the same reset).
// Font-safe ASCII: the ImGui default font has no padlock glyph.
static void
WaterOverrideLock(const SettingRow &r)
{
	if(!config || r.waterField < 0)
		return;
	if(r.waterField >= (int)WATER_FIELD_COUNT){
		if(dbglog_throttle("menu_row_waterfield"))
			dbglog("[Menu] row %s waterField %d out of range",
			       r.key ? r.key : "?", r.waterField);
		return;
	}
	WaterProfileField f = (WaterProfileField)r.waterField;
	if(!config->waterOverrides.IsOverridden(f))
		return;
	ImGui::SameLine();
	ImGui::TextColored(ImVec4(1.00f, 0.78f, 0.25f, 1.00f), "[lock]");
	if(ImGui::IsItemClicked()){
		config->waterOverrides.ClearOverride(f);
		if(dbglog_throttle("water_override"))
			dbglog("[Menu] water override cleared: %s", r.key ? r.key : "?");
	}
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Water style-profile override is active for this field:\n"
		                  "the INI value replaces the waterStyle constant.\n"
		                  "Click (or right-click the control) to reset it.");
}

// Reflections style-profile fallback (R6 pending): amber lock marker for a row
// bound to a ReflectionField. Visible while the Config value differs from the
// selected style's constant - the INI value then overrides the profile.
// Left-click writes the style constant back (the right-click menu offers the
// same reset). Font-safe ASCII: the ImGui default font has no padlock glyph.
static void
ReflectionOverrideLock(const SettingRow &r)
{
	if(!config || r.reflField < 0)
		return;
	if(r.reflField >= (int)REFL_FIELD_COUNT){
		if(dbglog_throttle("menu_row_reflfield"))
			dbglog("[Menu] row %s reflField %d out of range",
			       r.key ? r.key : "?", r.reflField);
		return;
	}
	ReflectionField f = (ReflectionField)r.reflField;
	if(!ReflectionFieldOverridden(f))
		return;
	ImGui::SameLine();
	ImGui::TextColored(ImVec4(1.00f, 0.78f, 0.25f, 1.00f), "[lock]");
	if(ImGui::IsItemClicked()){
		if(!ReflectionFieldReset(f) && dbglog_throttle("menu_row_refl_reset"))
			dbglog("[Menu] reflection override reset failed: field %d (row %s)",
			       (int)f, r.key ? r.key : "?");
	}
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Reflection style-profile override is active for this field:\n"
		                  "the INI value differs from the %s constant.\n"
		                  "Click (or right-click the control) to reset it.\n"
		                  "R6 ReflectionProfile integration is pending - the style\n"
		                  "presets are menu-local for now.",
		                  PresetChoiceName(s_reflChoice, s_reflChoice.active));
}

// One inventory row: [label] [control] [INI key]  — hover the label or key for
// the value + note. Returns true when the user changed something.
bool
DrawSettingRow(const SettingRow &r)
{
	static const float kCtlX = 260.0f;
	static const float kCtlW = 180.0f;
	static const float kKeyX = 470.0f;
	// Right edge captured before any item is submitted, so the state pill
	// can sit at the end of the row without shifting the key column.
	const float rowRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
	bool grey = RowIsGrey(r);
	char eff[64];
	const char *why = NULL;
	const char *inactive = NULL;
	bool hard = RowHardOverride(r, eff, sizeof(eff), &why);
	// Always evaluate the bypass reason: a hard override and a bypassed
	// pass can both be true, and the tooltip must carry both.
	inactive = RowInactiveReason(r);
	const char *warn = (!hard && !inactive) ? RowWarnReason(r) : NULL;
	bool dim = grey || hard || inactive;

	// column 1 — label
	ImGui::AlignTextToFramePadding();
	const char *label = r.label ? r.label : "";
	if(dim)
		ImGui::TextDisabled("%s", label);
	else
		ImGui::TextUnformatted(label);
	RowKeyTooltip(r, grey, hard ? eff : NULL, hard ? why : NULL, inactive, warn);
	WaterOverrideLock(r);	// water-unify step 2: style-profile lock marker
	ReflectionOverrideLock(r);	// reflections fallback: style-profile lock marker

	// column 2 — control (disabled only for a hard runtime override; an
	// inactive detail control stays editable so values can be staged before
	// the master switch is turned on)
	ImGui::SameLine(kCtlX);
	if(hard)
		ImGui::BeginDisabled();
	bool changed = DrawRowControl(r, kCtlW);
	if(hard)
		ImGui::EndDisabled();
	if(!hard && r.key)
		RowResetPopup(r);

	// column 3 — INI key + right-aligned state pill. The pill replaces the
	// old "(overridden)/(inactive)" text suffix; the tooltip still carries
	// the full reason. The MODE pill (when the active profile owns this key)
	// sits just left of the state pill and never disables the control.
	ImGui::SameLine(kKeyX);
	ImGui::TextDisabled("%s", r.key ? r.key : "");

	DmBadgeKind kind = DM_BADGE_NEW;
	bool haveBadge = true;
	if(hard)
		kind = DM_BADGE_OVERRIDDEN;
	else if(inactive)
		kind = DM_BADGE_INACTIVE;
	else if(warn)
		kind = DM_BADGE_WARN;
	else if(MenuCore_RowNeedsRestart(r.key))
		kind = DM_BADGE_RESTART;
	else if(RowIsNewKey(r.key))
		kind = DM_BADGE_NEW;
	else
		haveBadge = false;

	const float pillRight = rowRight - 4.0f;
	if(RowModeOwned(r)){
		char modeTip[192];
		RowModeBadgeTip(r, modeTip, sizeof(modeTip));
		const float reserved = haveBadge ? StatusBadgeSize(kind).x + 6.0f : 0.0f;
		const float modeRight = pillRight - reserved;
		// Keep the key text readable: skip the MODE pill in very narrow rows
		// instead of letting either pill overlap the key column.
		if(modeRight - ModeOwnedBadgeSize().x >= ImGui::GetItemRectMax().x + 8.0f)
			DrawModeOwnedBadge(modeTip, modeRight);
	}
	if(haveBadge)
		DrawStatusBadge(kind, pillRight);

	return FinishRowEdit(r, changed);
}

// Compact row shape: [label .............. control]. Kept for narrow
// embeddings (DrawRowsFrom's compact flag); the master-detail panes use
// the wide three-column row, but the shape and its write path are identical.
// Label sits on the left, the control is right-aligned so every control in
// the pane forms one clean column; hover the label for the INI key + note.
static bool
DrawSettingRowCompact(const SettingRow &r)
{
	const float kCtlW = 180.0f;
	bool grey = RowIsGrey(r);
	char eff[64];
	const char *why = NULL;
	const char *inactive = NULL;
	bool hard = RowHardOverride(r, eff, sizeof(eff), &why);
	inactive = RowInactiveReason(r);	// see DrawSettingRow: report both reasons
	const char *warn = (!hard && !inactive) ? RowWarnReason(r) : NULL;
	bool dim = grey || hard || inactive;

	float x = ImGui::GetCursorPosX();			// window-local x at the row start
	float avail = ImGui::GetContentRegionAvail().x;	// to the right content edge
	const float rowStartX = ImGui::GetCursorScreenPos().x;
	float w = kCtlW;
	if(avail - 12.0f < w)
		w = (std::max)(60.0f, avail - 12.0f);	// ImMax needs imgui_internal.h; (std::max) avoids windows.h max macro

	ImGui::AlignTextToFramePadding();
	if(dim)
		ImGui::TextDisabled("%s", r.label ? r.label : "");
	else
		ImGui::TextUnformatted(r.label ? r.label : "");
	RowKeyTooltip(r, grey, hard ? eff : NULL, hard ? why : NULL, inactive, warn);

	// State pill inline after the label, but only when it fits before the
	// right-aligned control. Compact rows never take the wide row's
	// right-edge pill, so nothing can overlap a slider. A mode-owned row
	// draws the quieter MODE pill first, then the state pill after it.
	const bool restart = MenuCore_RowNeedsRestart(r.key);
	DmBadgeKind kind = DM_BADGE_NEW;
	bool haveBadge = true;
	if(hard)
		kind = DM_BADGE_OVERRIDDEN;
	else if(inactive)
		kind = DM_BADGE_INACTIVE;
	else if(warn)
		kind = DM_BADGE_WARN;
	else if(restart)
		kind = DM_BADGE_RESTART;
	else if(RowIsNewKey(r.key))
		kind = DM_BADGE_NEW;
	else
		haveBadge = false;

	const bool owned = RowModeOwned(r);
	const float modeW = owned ? ModeOwnedBadgeSize().x : 0.0f;
	const float badgeW = haveBadge ? StatusBadgeSize(kind).x : 0.0f;
	const float totalW = modeW + badgeW + ((owned && haveBadge) ? 6.0f : 0.0f);
	const float labelEnd = ImGui::GetItemRectMax().x;
	const float ctlLeftX = rowStartX + avail - w;
	if(totalW > 0.0f && labelEnd + 8.0f + totalW < ctlLeftX - 4.0f){
		float px = labelEnd + 8.0f;
		if(owned){
			char modeTip[192];
			RowModeBadgeTip(r, modeTip, sizeof(modeTip));
			DrawModeOwnedBadge(modeTip, px + modeW);
			px += modeW + 6.0f;
		}
		if(haveBadge)
			DrawStatusBadge(kind, px + badgeW);
	}

	ImGui::SameLine(x + avail - w);
	if(hard)
		ImGui::BeginDisabled();
	bool changed = DrawRowControl(r, w);
	if(hard)
		ImGui::EndDisabled();
	if(!hard && r.key)
		RowResetPopup(r);
	return FinishRowEdit(r, changed);
}

// Case-insensitive substring (ASCII; keys/labels are ASCII).
static bool
ContainsCI(const char *hay, const char *needle)
{
	if(!hay)
		return false;
	if(!needle || !needle[0])
		return true;
	for(const char *h = hay; *h; h++){
		const char *a = h, *b = needle;
		while(*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)){
			a++;
			b++;
		}
		if(!*b)
			return true;
	}
	return false;
}

// True when the row's live value still equals its parser default (the
// "Changed only" filter hides these). Rows with no kKeyDefaults entry are
// always shown — we cannot prove they are unchanged.
bool
RowIsChanged(const SettingRow &r)
{
	float d;
	if(!RowDefaultValue(r, &d))
		return true;
	if(!r.ptr && r.kind != RK_NOISEQ){
		if(RowNeedsLivePtr(r) && dbglog_throttle("menu_row_unbound"))
			dbglog("[Menu] changed-check: row %s has no live variable (kind=%d)",
			       r.key ? r.key : "?", (int)r.kind);
		return true;
	}
	double cur;
	switch(r.kind){
	case RK_BOOL:   cur = (*(int*)r.ptr) ? 1 : 0; break;
	case RK_BOOL8:  cur = *(bool*)r.ptr ? 1 : 0; break;
	case RK_MASK:   cur = (*(int*)r.ptr & r.base) ? 1 : 0; break;
	case RK_INT:    cur = (double)*(int*)r.ptr; break;
	case RK_FLOAT:  cur = (double)*(float*)r.ptr; break;
	case RK_ENUM:   cur = (double)*(int*)r.ptr; break;
	case RK_STATIC: cur = (double)*(int*)r.ptr; break;
	case RK_STATICB:cur = *(bool*)r.ptr ? 1 : 0; break;
	case RK_STATICF:cur = (double)*(float*)r.ptr; break;
	case RK_NOISEQ: cur = (double)menuGetNoiseQuality(); break;
	default:        return true;
	}
	// Ints/bools/enums compare exactly; floats allow a small epsilon so a
	// to_string round-trip (6 significant digits) does not read as "changed".
	if(r.kind == RK_FLOAT || r.kind == RK_STATICF){
		double diff = cur - (double)d;
		if(diff < 0.0) diff = -diff;
		return diff > 1e-4;
	}
	return cur != (double)d;
}

bool
RowMatches(const SettingRow &r, const char *filter)
{
	if(s_filterChanged && !RowIsChanged(r))
		return false;
	if(filter == NULL || filter[0] == '\0')
		return true;
	if(ContainsCI(r.key, filter) || ContainsCI(r.label, filter) ||
	   ContainsCI(r.grp, filter) || ContainsCI(r.note, filter))
		return true;
	if(r.names){
		for(int i = 0; r.names[i]; i++)
			if(ContainsCI(r.names[i], filter))
				return true;
	}
	return false;
}

// Draw every row of one tab or of an explicit row list (the All Settings
// coverage view reuses the exact same row/control path). compact=true
// switches to the main-pane row shape: [label ... control], no INI-key column.
bool
DrawRowsFrom(const std::vector<SettingRow> &rows, const char *tab,
             const char *filter, bool compact)
{
	bool changed = false;

	if(!tab){
		if(dbglog_throttle("menu_rows_tab"))
			dbglog("[Menu] DrawRowsFrom: NULL tab, %d row(s) skipped", (int)rows.size());
		return false;
	}
	for(size_t i = 0; i < rows.size(); ){
		const SettingRow &first = rows[i];
		if(!first.tab){
			if(dbglog_throttle("menu_rows_badrow"))
				dbglog("[Menu] DrawRowsFrom: row %d has NULL tab (key=%s) - skipped",
				       (int)i, first.key ? first.key : "?");
			i++;
			continue;
		}
		if(strcmp(first.tab, tab) != 0){
			i++;
			continue;
		}
		std::string t0 = first.tab;
		std::string g0 = first.grp ? first.grp : "";
		size_t j = i;
		bool anyVisible = false;
		for(; j < rows.size() && rows[j].tab && t0 == rows[j].tab &&
		      g0 == (rows[j].grp ? rows[j].grp : ""); j++)
			if(!RowHiddenByUiSkinGate(rows[j]) && RowMatches(rows[j], filter))
				anyVisible = true;

		if(anyVisible){
			// Aero glass group band with its own chevron. State is kept in
			// this window's ImGuiStorage, so it survives tab switches and
			// behaves exactly like a default-open CollapsingHeader.
			bool open = DrawGlassCollapsingHeader(g0.c_str(), true);
			if(open)
				for(size_t k = i; k < j; k++){
					if(RowHiddenByUiSkinGate(rows[k]) || !RowMatches(rows[k], filter))
						continue;
					bool drew = compact ? DrawSettingRowCompact(rows[k]) : DrawSettingRow(rows[k]);
					if(drew)
						changed = true;
				}
		}
		i = j;
	}
	return changed;
}

bool
DrawRowsForTab(const char *tab, const char *filter, bool compact)
{
	return DrawRowsFrom(GetSettingRows(), tab, filter, compact);
}

