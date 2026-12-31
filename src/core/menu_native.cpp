#include "main_internal.h"
#include "menu_native.h"
#include "menu_core.h"
#include <string.h>
#include <stdio.h>

// Native SA front-end page host (docs/reports/native-menu-polish.md).
//
// - ADVANCED screen (27) item 7 = "SkyGFX+" opens a slot-4 page-swap page
//   tree driven by the settings registry through menu_native_bridge.cpp.
// - Page rows are drawn with the exact vanilla DrawStandardMenus conventions
//   (fonts/scale/edge/colours/right column/selection arrow/30px row step).
// - No D3D9 hook. Hook sites byte-verified; detours SEH-fenced.

extern void IniPathForSlot(int slot, char *out, int outSize);
extern char asipath[MAX_PATH];

namespace {

// ---- CMenuManager / front-end constants (GTA SA v1.0 US) ----------------
const DWORD kAScreensBase               = 0x8CE008;
const DWORD kScreenStride               = 0xE2;
const int   kScreenDisplay              = 4;
const int   kScreenMap                  = 5;
const int   kScreenBrief                = 2;
const int   kScreenAdvanced             = 27;
const int   kScreenGoBack               = -2;
const DWORD kScreenDisplayAddr          = 0x8CE390; // base + 4*0xE2

const DWORD kOffCurrentItem             = 0x54; // int32 m_nCurrentScreenItem
const DWORD kOffMapLoaded               = 0x78; // bool  m_bMapLoaded
const DWORD kOffFrontEndSprites         = 0xF8; // CSprite2d m_aFrontEndSprites[0]
const DWORD kOffCurrentScreen           = 0x15D; // int8 m_nCurrentScreen
const DWORD kOffPrevScreen              = 0x15E; // int8 m_nPrevScreen
const DWORD kOffControllerError         = 0x1AEA; // int8 m_ControllerError
const DWORD kOffPrefsAA                 = 0xC8;
const DWORD kOffDisplayAA               = 0xCC;
const DWORD kOffPrefsVideoMode          = 0xD4;
const DWORD kOffDisplayVideoMode        = 0xD8;

// GetNumberOfMenuOptions cache (s_PrevScreen key + m_nNumberOfMenuOptions byte).
const DWORD kMenuOptionCacheKeyAddr     = 0x8CDFF0;
const DWORD kMenuOptionCountAddr        = 0xBA8269;

const int   kAdvSkyRowIndex             = 7;
// A16 (ch 87 step 2): '+' (0x2B) maps to glyph id 11 (exe 0x7199B3
// "sub al,0x20" -> PrintChar 0x718A10 col=id&0xF row=id>>4). In the menu
// font2 atlas (models/fonts.txd DXT3 512x512, CFont::Sprite[0] "font2")
// cell col 11 row 0 is a comma/hook mark, not a plus; the cross glyph is
// id 10 ('*'). Brand/title literal therefore uses the fallback spelling
// without '+' (native-menu-art-direction.md:104,146-151).
// Debrand pass (docs/reports/native-menu-debrand.md): neutral front-end
// wording only. The root title is Title Case like vanilla screen titles;
// the screen-27 row is an uppercase vanilla list item.
const char* const kBrandTitle           = "Graphics";
const char* const kAdvSkyLabel          = "ADVANCED SETTINGS";
const char* const kRootTitle            = kBrandTitle;

// A16 (ch 87 step 4): CFont style state block (Font.cpp:21-43;
// vanilla-conventions.md:66) 0xC71A60 m_Color .. 0xC71A9C outline/shadow.
// Snapshot before our draw, restore after on every exit path.
const DWORD kCFontStateAddr             = 0xC71A60;
const DWORD kCFontStateSize             = 0x3D; // 0xC71A60..0xC71A9C inclusive

// Vanilla menu action / entry types / align (MenuManager_Internal.h).
const unsigned char kActBack            = 2;   // MENU_ACTION_BACK
const unsigned char kActMenu            = 5;   // MENU_ACTION_MENU
const unsigned char kActRow             = 102; // SkyGFX option row (custom, unknown to vanilla)
const unsigned char kActSkip            = 20;  // A12: MENU_ACTION_SKIP (vanilla Up/Down skip)
const unsigned char kTypeEnter          = 11;  // TI_ENTER
const unsigned char kTypeOption         = 12;  // TI_OPTION
const unsigned char kAlignLeft          = 1;   // MENU_ALIGN_LEFT
const unsigned char kAlignRight         = 2;   // MENU_ALIGN_RIGHT
const unsigned char kAlignCenter        = 3;   // MENU_ALIGN_CENTER

// Font alignment enum (eFontAlignment: CENTER=0, LEFT=1, RIGHT=2).
const unsigned char kFontCenter         = 0;
const unsigned char kFontLeft           = 1;
const unsigned char kFontRight          = 2;
const unsigned char kFontGothic         = 0;
const unsigned char kFontSubtitles      = 1;
const unsigned char kFontMenu           = 2;
const unsigned char kFontPricedown      = 3;

// Vanilla DrawStandardMenus geometry (640x448 base canvas).
const int   kRowX                       = 57;   // display/advanced option rows start X
const int   kRowFirstY                  = 100;  // AUDIO_SETTINGS row0 Y; 12 slots @30 fit 100..430 <= 448
const int   kRowStepY                   = 30;   // vanilla lineHeight (TI_MPACK 20 not used)
const int   kCenterX                    = 320;  // DEFAULT_CONTENT_X
const float kValueX                     = 600.0f; // SCREEN_STRETCH_FROM_RIGHT(40) == StretchX(600)
const float kTitleX                     = 40.0f;
const float kTitleY                     = 28.0f;
const float kTitleScaleX                = 1.3f;
const float kTitleScaleY                = 2.1f;
const float kRowScaleX                  = 0.7f;
const float kRowScaleY                  = 1.0f;
const float kArrowLeftPad               = 40.0f;
const float kArrowWidth                 = 32.0f;
const float kArrowUp                    = 47.0f;
const float kArrowDown                  = 5.0f;

const DWORD kDrawCallSite               = 0x57BA58;
const DWORD kDrawTarget                 = 0x5794A0;
const DWORD kProcessMenuOptionsSite     = 0x576FE0;
const DWORD kSwitchToNewScreenSite      = 0x573680;

const DWORD kEditDebounceMs             = 200;  // vanilla slider repeat gate
const DWORD kPresetConfirmWindowMs      = 2000; // A4: press-twice preset confirm window
const DWORD kResetConfirmWindowMs       = 2000; // A5: press-twice reset confirm window
// A14 (ch 85 / ch 68): L/R repeat acceleration — INT/FLOAT rows only.
const int   kRepeatFastAfter            = 6;    // first 6 accepted repeats x1, then x4
const int   kRepeatFastMult             = 4;    // acceleration multiplier (numeric only)
const int   kRepeatCountCap             = 100000; // bounded repeat counter
const DWORD kRepeatIdleResetMs          = 500;  // release/idle proxy (ch 68)

// ---- vanilla menu palette (MenuManager.h / HudColours.cpp) --------------
struct RGBA { unsigned char r, g, b, a; };
const RGBA kColTitle         = { 172, 203, 241, 255 }; // HUD_COLOUR_LIGHT_BLUE (3)
const RGBA kColTextSelected  = { 172, 203, 241, 255 }; // MENU_TEXT_SELECTED
const RGBA kColTextNormal    = {  74,  90, 107, 255 }; // MENU_TEXT_NORMAL
const RGBA kColTextDisabled  = {  14,  30,  47, 255 }; // MENU_TEXT_DISABLED
const RGBA kColBlack         = {   0,   0,   0, 255 }; // HUD_COLOUR_BLACK / MENU_BG
const RGBA kColWhite         = { 255, 255, 255, 255 }; // selection arrow

// ---- Style Spec v1 tokens (docs/reports/gta6-menu-visual-research.md) ----
// P0 scaffolding: palette/type/geometry tokens declared here, consumed by the
// P1-P3 draw phases. Colours use the same RGBA byte packing as kCol* above;
// rgba(...,a) tokens convert with round(alpha*255).
const RGBA kViNight          = { 0x0D, 0x0C, 0x1A, 255 }; // #0D0C1A ground / text on solid
const RGBA kViDuskTop        = { 0x1F, 0x1F, 0x38, 255 }; // #1F1F38 dusk gradient top
const RGBA kViDuskBottom     = { 0x0C, 0x0D, 0x1B, 255 }; // #0C0D1B dusk gradient bottom
const RGBA kViPanel          = {  20,  19,  38, 224 }; // rgba(20,19,38,0.88); solid #141326
const RGBA kViPanelBorder    = { 204, 194, 245,  56 }; // rgba(204,194,245,0.22)
const RGBA kViDivider        = { 204, 194, 245,  36 }; // rgba(204,194,245,0.14)
const RGBA kViSelectedBar    = { 255, 249, 203,  41 }; // rgba(255,249,203,0.16)
const RGBA kViSelectedSolid  = { 255, 249, 203, 255 }; // #FFF9CB armed / confirm fill
const RGBA kViRailPink       = { 255, 178, 198, 255 }; // #FFB2C6 rail band x36
const RGBA kViRailCoral      = { 255, 140, 112, 255 }; // #FF8C70 rail band x37
const RGBA kViRailOrange     = { 255, 145,  77, 255 }; // #FF914D rail band x38
const RGBA kViTextTitle      = { 255, 249, 203, 255 }; // #FFF9CB
const RGBA kViTextBody       = { 204, 194, 245, 255 }; // #CCC2F5
const RGBA kViTextSecondary  = { 204, 194, 245, 184 }; // rgba(204,194,245,0.72) ~#9C95BE
const RGBA kViTextDisabled   = { 204, 194, 245,  87 }; // rgba(204,194,245,0.34) ~#55516E
const RGBA kViTextOnSolid    = { 0x0D, 0x0C, 0x1A, 255 }; // #0D0C1A text on vi-selected-solid
const RGBA kViPink           = { 255, 178, 198, 255 }; // #FFB2C6 [LOCKED] / bundle mark
const RGBA kViPeach          = { 255, 212, 168, 255 }; // #FFD4A8 [RESTART] / warnings
const RGBA kViAqua           = { 184, 240, 234, 255 }; // #B8F0EA [GATED]
const RGBA kViLime           = { 230, 255, 163, 255 }; // #E6FFA3 [MODIFIED]
const RGBA kViCoral          = { 255, 140, 112, 255 }; // #FF8C70 error / destructive
const RGBA kViFocusRing      = { 255, 249, 203, 140 }; // rgba(255,249,203,0.55)

// 6-stop sunset ramp: keylines, active-tab underline, 3 px rail and large
// shapes ONLY; never body text, row values or state markers.
struct StyleRampStop { const char* name; RGBA colour; };
const StyleRampStop kStyleSunsetRamp[6] = {
	{ "dusk",      {  76,  95, 202, 255 } }, // #4C5FCA
	{ "orchid",    { 129,  61, 187, 255 } }, // #813DBB
	{ "flamingo",  { 204,  70, 160, 255 } }, // #CC46A0
	{ "coral",     { 247, 102, 133, 255 } }, // #F76685
	{ "tangerine", { 255, 136,  95, 255 } }, // #FF885F
	{ "amber",     { 255, 169,  72, 255 } }, // #FFA948
};

// ---- UI skin selector (P1-boot / ui_preset) -------------------------------
// customSkinning gates menu-row visibility only; ui_preset is honoured at boot
// regardless. SA = classic San Andreas look (pre-V1 baseline palette/behaviour);
// V = GTA V look (Style Spec v1 vi-* tokens, the V-wave landed skin). Default
// is SA when config is missing or uiPreset is not exactly "V"/"v".
static inline bool UiSkin_IsV(void)
{
	if(!config) return false;
	const char c0 = config->uiPreset[0];
	const char c1 = config->uiPreset[1];
	return (c0 == 'V' || c0 == 'v') && c1 == '\0';
}

struct UiPalette {
	RGBA textTitle;
	RGBA textBody;
	RGBA textSecondary;
	RGBA textDisabled;
	RGBA selectedBar;
	RGBA selectedSolid;
	RGBA textOnSolid;
	RGBA rail[3];
	RGBA divider;
	RGBA underline[3];
	RGBA dropColor;
	RGBA pink;
	RGBA peach;
	RGBA aqua;
	RGBA lime;
	RGBA coral;
	RGBA focusRing;
	RGBA night;
	RGBA duskTop;
	RGBA duskBottom;
};

// V skin: byte-identical to current Style Spec v1 vi-* values.
static const UiPalette kPalV = {
	/*textTitle*/     { 255, 249, 203, 255 }, // kViTextTitle
	/*textBody*/      { 204, 194, 245, 255 }, // kViTextBody
	/*textSecondary*/ { 204, 194, 245, 184 }, // kViTextSecondary
	/*textDisabled*/  { 204, 194, 245,  87 }, // kViTextDisabled
	/*selectedBar*/   { 255, 249, 203,  41 }, // kViSelectedBar
	/*selectedSolid*/ { 255, 249, 203, 255 }, // kViSelectedSolid
	/*textOnSolid*/   { 0x0D, 0x0C, 0x1A, 255 }, // kViTextOnSolid
	/*rail*/          { { 255, 178, 198, 255 }, { 255, 140, 112, 255 }, { 255, 145,  77, 255 } },
	/*divider*/       { 204, 194, 245,  36 }, // kViDivider
	/*underline*/     { { 204,  70, 160, 255 }, { 247, 102, 133, 255 }, { 255, 136,  95, 255 } }, // ramp 2,3,4
	/*dropColor*/     { 0x0D, 0x0C, 0x1A, 255 }, // kViNight
	/*pink*/          { 255, 178, 198, 255 },
	/*peach*/         { 255, 212, 168, 255 },
	/*aqua*/          { 184, 240, 234, 255 },
	/*lime*/          { 230, 255, 163, 255 },
	/*coral*/         { 255, 140, 112, 255 },
	/*focusRing*/     { 255, 249, 203, 140 },
	/*night*/         { 0x0D, 0x0C, 0x1A, 255 }, // kViNight
	/*duskTop*/       { 0x1F, 0x1F, 0x38, 255 }, // kViDuskTop
	/*duskBottom*/    { 0x0C, 0x0D, 0x1B, 255 }, // kViDuskBottom
};

// SA classic skin: pre-V1 baseline SA menu palette (kColTitle/TextNormal/
// TextDisabled) with geometry/layout kept identical. Bar/rail kept subtle
// (navy bar + SA light-blue rail) to preserve 12-slot selection visibility
// without the VI cream bar; eyebrow/bundle/crumb/underline/footer-divider
// chrome is hidden in SA mode (pre-V1 plain-title look).
static const UiPalette kPalSA = {
	/*textTitle*/     { 172, 203, 241, 255 }, // kColTitle (SA light blue)
	/*textBody*/      {  74,  90, 107, 255 }, // kColTextNormal
	/*textSecondary*/ {  74,  90, 107, 255 }, // classic muted
	/*textDisabled*/  {  14,  30,  47, 255 }, // kColTextDisabled
	/*selectedBar*/   {  10,  14,  22, 140 }, // subtle navy (rgba(10,14,22,0.55))
	/*selectedSolid*/ { 172, 203, 241, 255 }, // solid SA blue (armed confirm)
	/*textOnSolid*/   {   0,   0,   0, 255 }, // black on solid SA blue
	/*rail*/          { { 172, 203, 241, 255 }, { 172, 203, 241, 255 }, { 172, 203, 241, 255 } },
	/*divider*/       {  74,  90, 107,  70 }, // subtle SA divider
	/*underline*/     { { 172, 203, 241, 255 }, { 172, 203, 241, 255 }, { 172, 203, 241, 255 } },
	/*dropColor*/     {   0,   0,   0, 255 }, // kColBlack
	/*pink*/          { 255, 178, 198, 255 }, // keep markers visible
	/*peach*/         { 255, 212, 168, 255 },
	/*aqua*/          { 184, 240, 234, 255 },
	/*lime*/          { 230, 255, 163, 255 },
	/*coral*/         { 255, 140, 112, 255 },
	/*focusRing*/     { 172, 203, 241, 140 },
	/*night*/         { 0x0D, 0x0C, 0x1A, 255 },
	/*duskTop*/       { 0x1F, 0x1F, 0x38, 255 },
	/*duskBottom*/    { 0x0C, 0x0D, 0x1B, 255 },
};

static inline const UiPalette& UiSkin_Pal(void)
{
	return UiSkin_IsV() ? kPalV : kPalSA;
}

// P1-boot (ui_preset): row visibility gate. customSkinning gates visibility of
// the UI look row only; ui_preset is still applied at boot. Registry untouched.
// One predicate with the ImGui side (RowHiddenByUiSkinGate -> MenuCore).
static bool NativeMenu_RowHiddenBySkinKey(const char* key)
{
	return MenuCore_RowHiddenBySkinGate(key, config);
}

static void NativeMenu_SkinReceiptMaybe(void)
{
	static int s_lastCs = -1;
	static char s_lastPreset[8] = "";
	const int cs = (config ? config->customSkinning : 0);
	const char* pr = UiSkin_IsV() ? "V" : "SA";
	const bool changed = (cs != s_lastCs) || (strncmp(s_lastPreset, pr, 7) != 0);
	if(!changed) return;
	s_lastCs = cs;
	strncpy(s_lastPreset, pr, 7);
	s_lastPreset[7] = '\0';
	if(dbglog_throttle("NativeMenu.skin"))
		dbglog("[NativeMenu] skin ui_preset=%s customSkinning=%d", s_lastPreset, s_lastCs);
}

// Type scale (base 640x448 units; CFont GetHeight() = 18 * scaleY).
struct StyleTypeToken {
	const char*   role;
	unsigned char face;      // eFontStyle: 0 gothic, 1 subtitles, 2 menu, 3 pricedown
	float         scaleX;
	float         scaleY;
	RGBA          colour;
	signed char   edge;
	bool          dropNight; // drop colour vi-night (else none)
};
const StyleTypeToken kStyleType[] = {
	{ "eyebrow",     kFontMenu,      0.36f, 0.55f, kViTextSecondary, 0, false },
	{ "bundle",      kFontPricedown, 0.70f, 1.10f, kViPink,          1, true  },
	{ "bundle_sub",  kFontMenu,      0.30f, 0.45f, kViTextSecondary, 0, false },
	{ "title",       kFontPricedown, 0.95f, 1.65f, kViTextTitle,     1, true  },
	{ "crumb",       kFontMenu,      0.42f, 0.62f, kViTextSecondary, 0, false },
	{ "group",       kFontMenu,      0.52f, 0.80f, kViTextSecondary, 0, false },
	{ "desc",        kFontSubtitles, 0.46f, 0.85f, kViTextSecondary, 0, false },
	{ "row",         kFontMenu,      0.70f, 1.00f, kViTextBody,      0, false },
	{ "value",       kFontMenu,      0.70f, 1.00f, kViTextBody,      0, false },
	{ "marker",      kFontMenu,      0.50f, 0.75f, kViTextSecondary, 0, false },
	{ "armed",       kFontMenu,      0.70f, 1.00f, kViTextOnSolid,   0, false },
	{ "footer_note", kFontMenu,      0.40f, 0.60f, kViTextSecondary, 0, false },
};
const int kStyleTypeCount = (int)(sizeof(kStyleType) / sizeof(kStyleType[0]));

// Geometry (base 640x448 units, scaled via StretchX/Y at draw time).
const int   kStyleRowPitch       = 30;   // Y = 100 + 30*i, i=0..11
const int   kStyleRowY0          = 100;  // first row slot (Y=100..430)
const int   kStyleSlotBudget     = 12;   // 12-slot hard budget
const int   kStyleLabelX         = 57;
const float kStyleValueX         = 600.0f;
const int   kStyleBarX0          = 36;
const int   kStyleBarX1          = 604;  // width 568, 24 px high
const int   kStyleBarYUp         = 3;    // bar top = Y-3
const int   kStyleBarYDown       = 21;   // bar bottom = Y+21
const int   kStyleRailX0         = 36;   // rail bands at 36, 37, 38
const int   kStyleRailW          = 3;
const int   kStyleDividerH       = 1;
const int   kStyleFooterDividerY = 424;
const float kStyleTitleX         = 40.0f;
const float kStyleTitleY         = 26.0f;
const int   kStyleTitleMaxW      = 480;
const float kStyleCrumbX         = 40.0f;
const float kStyleCrumbY         = 62.0f;
const int   kStyleCenterX        = 320;
const int   kStyleMoreY          = 400;
const int   kStyleBackY          = 430;
const int   kStyleSafeMargin     = 24;   // 24 px side safe margin (bar inset 12)
const DWORD kStyleBarMs          = 140;  // selection bar / tab underline move
const DWORD kStylePageMs         = 120;  // page-in fade + 4 px slide
const DWORD kStyleArmedMs        = 90;   // armed confirm fill
const int   kStyleSnapRowJump    = 3;    // row jump > 3 snaps
const int   kStylePageSlideY     = 4;    // max page-in slide base px
// P1 (V2) layout helpers: hairlines + measured text truncation (base units).
const int   kStyleDividerX0      = 40;   // 1 px vi-divider left edge
const int   kStyleDividerX1      = 604;  // 1 px vi-divider right edge
const int   kStyleGroupDividerDy = 24;   // group-header hairline below row Y
const float kStyleLabelRightEdge = 520.0f; // label budget right edge (base px)
const float kStyleValueMaxWidth  = 400.0f; // right-column value truncation cap
const float kStyleColumnGap      = 12.0f;  // min gap label <-> value (base px)
// Row/value glyph edge: 0 per Style Spec v1; 1 = edge + vi-night drop fallback
// if runtime legibility fails (single switch, no user setting).
const signed char kStyleTextEdgeFallback = 0;
// P2 (V4) shell chrome geometry + safe margins (base 640x448 units).
const float kStyleEyebrowX       = 40.0f;  // brand eyebrow left (inside 24 px margin)
const float kStyleEyebrowY       = 14.0f;  // brand eyebrow top (below 12 px top margin)
const float kStyleBundleRightX   = 604.0f; // bundle mark right edge
const float kStyleBundleY        = 18.0f;  // bundle mark "VI" top
const float kStyleBundleSubY     = 38.0f;  // "LAUNCH SERIES" beneath the mark
const float kStyleCrumbRightX    = 604.0f; // breadcrumb strip right edge
const int   kStyleCrumbUnderlineY = 74;    // active-segment underline top
const int   kStyleCrumbUnderlineH = 2;     // active-segment underline height
const int   kStyleCrumbUnderlineSegs = 3;  // sunset underline segment count
const int   kStyleCrumbUnderlineStops[3] = { 2, 3, 4 }; // flamingo, coral, tangerine
const int   kStyleCrumbMaxSegs   = 3;      // read-only strip: <= 3 segments
const float kStyleCrumbSepPad    = 6.0f;   // gap either side of the "/" separator
const float kStyleEyebrowGap     = 16.0f;  // min gap eyebrow -> bundle mark
const float kStyleTitleRightEdge = 520.0f; // title X + max width (40 + 480)
const int   kStyleCanvasH        = 448;    // base canvas height (bar bottom clamp)
const int   kStyleCanvasW        = 640;    // base canvas width
const int   kStyleSafeTop        = 12;     // top safe margin (12 L/R/bottom below)
const int   kStyleSafeBottom     = 0;      // bottom safe margin
// P3 (V8) backdrop geometry: 24 opaque dusk bands over the full canvas, 12
// bottom-right sunset wash bands (X 360..640, Y 260..448, alpha <= 16%),
// 6-segment 2 px sunset keyline across the canvas top edge (Y=0..2).
const int   kStyleBackdropBands  = 24;
const int   kStyleWashBands      = 12;
const int   kStyleWashMaxAlpha   = 40;     // floor(255 * 0.16) = 40 (~15.7% <= 16%)
const int   kStyleWashX0         = 360;
const int   kStyleWashX1         = 640;
const int   kStyleWashY0         = 260;
const int   kStyleWashY1         = 448;
const int   kStyleKeylineSegs    = 6;
const int   kStyleKeylineH       = 2;
const float kStyleDuskMidT       = 0.55f;  // vi-night around 55% height
// P1/P2 geometry invariants: the 30 px / 12-slot / X=57 / value 600 grid, the
// 24 px bar + 3 px rail, and the shell chrome inside the safe margins.
static_assert(kStyleRowPitch == kRowStepY, "style row pitch must match kRowStepY");
static_assert(kStyleRowY0 == kRowFirstY, "style row Y0 must match kRowFirstY");
static_assert(kStyleLabelX == kRowX, "style label X must match kRowX");
static_assert((int)kStyleValueX == (int)kValueX, "style value X must match kValueX");
static_assert(kStyleSlotBudget == 12, "style slot budget must stay 12");
static_assert(kStyleBarX0 == 36 && kStyleBarX1 == 604, "style bar X must stay 36..604");
static_assert(kStyleBarYUp + kStyleBarYDown == 24, "style bar height must stay 24");
static_assert(kStyleRailW == 3, "style rail width must stay 3");
static_assert(kStyleCanvasH == 448, "style canvas height must stay 448");
static_assert(kStyleSafeMargin == 24 && kStyleSafeTop == 12 && kStyleSafeBottom == 0,
	"style safe margins must stay 24 side / 12 top / 0 bottom");
static_assert(kStyleEyebrowX >= (float)kStyleSafeMargin && kStyleCrumbX >= (float)kStyleSafeMargin,
	"shell text must start inside the 24 px side margin");
static_assert(kStyleEyebrowY >= (float)kStyleSafeTop, "eyebrow must sit below the 12 px top margin");
static_assert(kStyleTitleX + (float)kStyleTitleMaxW == kStyleTitleRightEdge,
	"title max width must be 480 px from X=40");
static_assert(kStyleTitleRightEdge <= (float)kStyleBarX1, "title cap must stay inside X=604");
static_assert(kStyleBundleRightX <= (float)kStyleBarX1, "bundle mark must stay inside X=604");
static_assert(kStyleCrumbRightX <= (float)kStyleBarX1, "crumb strip must stay inside X=604");
static_assert((float)kStyleCrumbUnderlineY + (float)kStyleCrumbUnderlineH <= 76.0f,
	"crumb underline must end at Y=76 before the row grid");
static_assert(kStyleFooterDividerY > kStyleRowY0 && kStyleFooterDividerY < kStyleBackY,
	"footer divider must sit between the row grid and the Back row");
static_assert(kStyleCrumbMaxSegs == 3 && kStyleCrumbUnderlineSegs == 3,
	"crumb strip is 3 segments with a 3-segment sunset underline");
static_assert(kStyleCanvasW == 640, "style canvas width must stay 640");
static_assert(kStyleBackdropBands == 24 && kStyleWashBands == 12 && kStyleKeylineSegs == 6,
	"backdrop is 24 bands / 12 wash bands / 6 keyline segments");
static_assert(kStyleWashMaxAlpha <= 40, "wash alpha must stay <= 16% of 255 (40/255 = 15.69%)");
static_assert(kStyleWashX0 >= 0 && kStyleWashX1 <= kStyleCanvasW &&
	kStyleWashY0 >= 0 && kStyleWashY1 <= kStyleCanvasH, "wash bounds inside canvas");
static_assert(kStyleKeylineH >= 1 && kStyleKeylineH <= 2 && kStyleSafeTop >= kStyleKeylineH,
	"keyline sits at the canvas top edge, 1-2 px");

// ---- screen table layout (MenuManager_Internal.h) ------------------------
struct NativeMenuItem {
	unsigned char m_nActionType;
	char          m_szName[8];
	unsigned char m_nType;
	char          m_nTargetMenu;
	unsigned char _padB;
	unsigned short m_X;
	unsigned short m_Y;
	unsigned char m_nAlign;
	unsigned char _pad11;
};
struct NativeMenuScreen {
	char          m_szTitleName[8];
	char          m_nParentMenu;
	char          m_nStartEntry;
	NativeMenuItem m_aItems[12];
};
static_assert(sizeof(NativeMenuItem) == 0x12, "NativeMenuItem size");
static_assert(sizeof(NativeMenuScreen) == 0xE2, "NativeMenuScreen size");

// ---- vanilla CFont / sprite / menu-manager entry points ------------------
typedef float (__thiscall *Stretch_t)(void* self, float v);
typedef void  (__cdecl   *CFont_SetScale_t)(float w, float h);
typedef void  (__cdecl   *CFont_SetColor_t)(RGBA color);
typedef void  (__cdecl   *CFont_SetFontStyle_t)(unsigned char style);
typedef void  (__cdecl   *CFont_SetDropColor_t)(RGBA color);
typedef void  (__cdecl   *CFont_SetEdge_t)(signed char edge);
typedef void  (__cdecl   *CFont_SetOrientation_t)(unsigned char align);
typedef void  (__cdecl   *CFont_SetWrapx_t)(float value);
typedef void  (__cdecl   *CFont_SetCentreSize_t)(float value);
typedef void  (__cdecl   *CFont_SetRightJustifyWrap_t)(float value);
typedef void  (__cdecl   *CFont_SetProportional_t)(bool on);
typedef void  (__cdecl   *CFont_SetBackground_t)(bool enable, bool includeWrap);
typedef void  (__cdecl   *CFont_PrintString_t)(float x, float y, const char* text);
typedef float (__cdecl   *CFont_GetStringWidth_t)(const char* text, int full, int scriptText);
typedef void  (__thiscall *Sprite_Draw_t)(void* sprite, const void* rect, const void* color);
typedef void  (__thiscall *ResetHelperText_t)(void* self);
typedef void  (__thiscall *DisplayHelperText_t)(void* self, const char* key);

static Stretch_t                 g_stretchX             = (Stretch_t)0x5733E0;
static Stretch_t                 g_stretchY             = (Stretch_t)0x573410;
static CFont_SetScale_t          g_fontSetScale         = (CFont_SetScale_t)0x719380;
static CFont_SetColor_t          g_fontSetColor         = (CFont_SetColor_t)0x719430;
static CFont_SetFontStyle_t      g_fontSetStyle         = (CFont_SetFontStyle_t)0x719490;
static CFont_SetWrapx_t          g_fontSetWrapx         = (CFont_SetWrapx_t)0x7194D0;
static CFont_SetCentreSize_t     g_fontSetCentreSize    = (CFont_SetCentreSize_t)0x7194E0;
static CFont_SetRightJustifyWrap_t g_fontSetRightWrap   = (CFont_SetRightJustifyWrap_t)0x7194F0;
static CFont_SetDropColor_t      g_fontSetDropColor     = (CFont_SetDropColor_t)0x719510;
static CFont_SetEdge_t           g_fontSetEdge          = (CFont_SetEdge_t)0x719590;
static CFont_SetProportional_t   g_fontSetProportional  = (CFont_SetProportional_t)0x7195B0;
static CFont_SetBackground_t     g_fontSetBackground    = (CFont_SetBackground_t)0x7195C0;
static CFont_SetOrientation_t    g_fontSetOrientation   = (CFont_SetOrientation_t)0x719610;
static CFont_PrintString_t       g_fontPrintString      = (CFont_PrintString_t)0x71A700;
static CFont_GetStringWidth_t    g_fontGetStringWidth   = (CFont_GetStringWidth_t)0x71A0E0;
static Sprite_Draw_t             g_spriteDraw           = (Sprite_Draw_t)0x728350;
static ResetHelperText_t         g_resetHelperText      = (ResetHelperText_t)0x57CD30;
static DisplayHelperText_t       g_displayHelperText    = (DisplayHelperText_t)0x57E240;

// Style Spec v1: CSprite2d::DrawRect(const CRect&, const CRGBA&) at 0x727B60
// (gta-reversed Sprite2d.cpp:333; same cdecl ABI as shadowContract.cpp:
// pointer to CRect (4 floats), pointer to CRGBA (4 bytes)). Call-only, never
// hooked; the wrapper below is SEH-fenced and never touches render state.
const DWORD kStyleDrawRectAddr          = 0x727B60;
typedef void (__cdecl *Sprite_DrawRect_t)(const void* rect, const void* color);
static Sprite_DrawRect_t g_styleDrawRect = (Sprite_DrawRect_t)kStyleDrawRectAddr;

typedef void (__thiscall *DrawStandardMenus_t)(void* self, int drawTitle);
static DrawStandardMenus_t g_drawStandardMenusOrig = (DrawStandardMenus_t)kDrawTarget;
typedef void (__thiscall *ProcessMenuOptions_t)(void* self, int pressedLR, unsigned char* cancelPressed, int acceptPressed);
static ProcessMenuOptions_t g_processMenuOptionsOrig = NULL;
typedef void (__thiscall *SwitchToNewScreen_t)(void* self, int screen);
static SwitchToNewScreen_t g_switchToNewScreenOrig = NULL;

static bool s_advRowInstalled = false;
static volatile LONG s_installReceiptDone = 0;

static NativeMenuItem s_advBackup7;
static NativeMenuItem s_advBackup8;
static bool s_advBackupValid = false;

static BYTE s_slot4Backup[sizeof(NativeMenuScreen)];
static bool s_slot4BackupValid = false;
static bool g_pageActive = false;
static DWORD g_lastEditTick = 0;

// ---- A15 (ch 86): page staleness token + slot-4 integrity state ----------
// Captured at every RebuildPage; compared against the live config pointer,
// registry row count, section count and config slot at draw/input/switch.
static const void* g_pageConfig = NULL;
static int   g_pageRowCountAtBuild = -1;
static int   g_pageSectionCountAtBuild = -1;
static int   g_pageConfigSlotAtBuild = -1;
static bool  s_displayCopyDone = false; // prefs->display copied once per page session

// ---- A14: input repeat / row-change tracking (POD statics only) ----------
static int   g_repeatCount = 0;
static DWORD g_repeatLastTick = 0;
static int   g_repeatDir = 0;
static int   g_repeatItem = -1;
static int   g_repeatPageType = -1;
static int   g_repeatPageSection = -1;
static int   g_repeatStackTop = -1;
static char  g_repeatRowKey[48] = { 0 };
static int   g_repeatReceiptStage = 0; // 0 none, 1 row logged, 2 accel logged

static int   g_inputLastItem = -1;
static int   g_inputLastPageType = -1;
static int   g_inputLastPageSection = -1;
static int   g_inputLastStackTop = -1;

// ---- Style Spec v1 helpers (P0): clocks, easing, measure, DrawRect -------
// Style animation clocks written ONLY by the input / page-open / rebuild
// writers below; draw paths read and never write. Start tick 0 means
// "unavailable / snap" (eased t reports 1.0 / 0.0 instantly). V1 adds the
// scaffolding with no callers (no visible change).
struct StyleClocks {
	DWORD selMs;       // selection bar / underline move start tick (0 = snap)
	DWORD pageMs;      // page-in start tick (0 = snap)
	DWORD armedMs;     // armed confirm fill start tick (0 = not armed / snap)
	int   prevRowY;    // last known selected row Y (base units; <0 = unknown)
	int   fromRowY;    // selection-bar slide start row Y (base units; <0 = snap)
	int   pageSerial;  // page-open / rebuild serial (bounded)
};
static StyleClocks g_styleClocks = { 0, 0, 0, 0, 0, 0 };

// Wrap-safe elapsed ms (unsigned subtraction, same pattern as existing
// debounce/confirm windows). startMs == 0 -> 0 (caller sees snap).
static DWORD Style_ClockElapsed(DWORD nowMs, DWORD startMs)
{
	if(startMs == 0) return 0;
	return (DWORD)(nowMs - startMs);
}

// Pure ease-out cubic: t = clamp(elapsed/dur, 0, 1); eased = 1 - (1-t)^3.
// durMs clamped to 0..1000; elapsed >= dur returns 1.0; dur 0 snaps.
static float Style_EaseOutCubic(DWORD elapsedMs, DWORD durMs)
{
	if(durMs == 0) return 1.0f;
	if(durMs > 1000) durMs = 1000;
	if(elapsedMs >= durMs) return 1.0f;
	float t = (float)elapsedMs / (float)durMs;
	float inv = 1.0f - t;
	return 1.0f - inv * inv * inv;
}

// Clock -> eased 0..1; startMs 0 (unavailable/reduced motion) snaps to 1.0.
static float Style_ClockT(DWORD nowMs, DWORD startMs, DWORD durMs)
{
	if(startMs == 0) return 1.0f;
	return Style_EaseOutCubic(Style_ClockElapsed(nowMs, startMs), durMs);
}

static float Style_ClampFloat(float v, float lo, float hi)
{
	if(!(v == v)) return lo; // NaN -> lo (never propagates)
	if(hi < lo) return lo;
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

// Scale a token colour's alpha by t (0..1, NaN -> 1). Draw-only helper; no
// statics, no heap. Used by the 120 ms page-in fade.
static RGBA Style_ScaleAlpha(RGBA c, float t)
{
	if(!(t == t)) t = 1.0f;
	if(t < 0.0f) t = 0.0f;
	if(t > 1.0f) t = 1.0f;
	int a = (int)((float)c.a * t + 0.5f);
	if(a < 0) a = 0;
	if(a > 255) a = 255;
	c.a = (unsigned char)a;
	return c;
}

// Linear blend a -> b by t (0..1, NaN -> 1), rounded per channel. Used by the
// 90 ms armed-confirm fill fade (vi-selected-bar -> vi-selected-solid).
static RGBA Style_BlendColor(RGBA a, RGBA b, float t)
{
	if(!(t == t)) t = 1.0f;
	if(t < 0.0f) t = 0.0f;
	if(t > 1.0f) t = 1.0f;
	int r = (int)((float)a.r + ((float)b.r - (float)a.r) * t + 0.5f);
	int g = (int)((float)a.g + ((float)b.g - (float)a.g) * t + 0.5f);
	int bl = (int)((float)a.b + ((float)b.b - (float)a.b) * t + 0.5f);
	int al = (int)((float)a.a + ((float)b.a - (float)a.a) * t + 0.5f);
	if(r < 0) r = 0; if(r > 255) r = 255;
	if(g < 0) g = 0; if(g > 255) g = 255;
	if(bl < 0) bl = 0; if(bl > 255) bl = 255;
	if(al < 0) al = 0; if(al > 255) al = 255;
	RGBA o;
	o.r = (unsigned char)r;
	o.g = (unsigned char)g;
	o.b = (unsigned char)bl;
	o.a = (unsigned char)al;
	return o;
}

// Bounded string length (never reads past capChars or the NUL).
static int Style_TextLenBounded(const char* text, int capChars)
{
	if(!text || capChars <= 0) return 0;
	int n = 0;
	while(n < capChars && text[n]) n++;
	return n;
}

// Bounded fallback width estimate (no statics): FONT_MENU average advance
// ~13.7 px at scaleX 1.0 (row scale 0.70 -> ~9.6 px/glyph).
static float Style_EstimateTextWidth(const char* text, int capChars, float scaleX)
{
	int n = Style_TextLenBounded(text, capChars);
	if(n <= 0) return 0.0f;
	float sx = (scaleX > 0.0f) ? scaleX : 0.0f;
	if(sx > 8.0f) sx = 8.0f; // bounded
	return (float)n * 13.7f * sx;
}

// Read-only text measure under the caller's CFont state: CFont::GetStringWidth
// (0x71A0E0) SEH-fenced, returns stretched screen px (same units as the
// arrow-offset call site / StretchX coordinates); falls back to the bounded
// estimate stretched to screen px when the call faults, the string is not
// NUL-terminated within capChars, or the width is non-finite/non-positive.
// No statics mutated, no heap.
static float Style_MeasureText(const char* text, int capChars, float scaleX)
{
	if(!text || !text[0]) return 0.0f;
	if(capChars <= 0) capChars = 256;
	int n = Style_TextLenBounded(text, capChars);
	if(n <= 0) return 0.0f;
	float w = -1.0f;
	if(n < capChars){
		__try {
			w = g_fontGetStringWidth(text, 1, 0);
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			w = -1.0f;
		}
	}
	if(!(w == w) || !(w > 0.0f)){
		// Fallback estimate is computed in base px; stretch it to screen px so
		// it matches GetStringWidth and the stretched layout coordinates.
		float est = Style_EstimateTextWidth(text, n, scaleX);
		float s = 1.0f;
		__try {
			if(RsGlobal && RsGlobal->MaximumWidth > 0)
				s = (float)RsGlobal->MaximumWidth / 640.0f;
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			s = 1.0f;
		}
		if(!(s > 0.0f) || s > 8.0f) s = 1.0f;
		return est * s;
	}
	return w;
}

// Screen-px span of a base-unit width under the caller's StretchX (linear-error
// safe: uses a coordinate difference instead of assuming a zero origin).
static float Style_StretchSpanX(void* self, float baseSpan)
{
	if(!self) return 0.0f;
	float v = g_stretchX(self, baseSpan) - g_stretchX(self, 0.0f);
	return (v > 0.0f) ? v : 0.0f;
}

// Filled rectangle via CSprite2d::DrawRect 0x727B60. Coordinates are
// caller-stretched screen px. DEAD/LIVE rect clamped to
// [-8..screenW+8] x [-8..screenH+8]; non-finite or degenerate rects are
// skipped. Rect memory layout matches DrawSelectionArrow / vanilla
// DrawBackground: { left, y2 (high y), right, y1 (low y) }. SEH-fenced, no
// heap, no render-state or Config/INI writes. Returns true when the call was
// made.
static bool Style_DrawRect(float x, float y, float w, float h, RGBA color)
{
	if(!(w > 0.0f) || !(h > 0.0f)) return false; // rejects <=0 and NaN
	float l = x, r = x + w, lowY = y, highY = y + h;
	if(!(l == l) || !(r == r) || !(lowY == lowY) || !(highY == highY)) return false;
	float sw = 640.0f, sh = 448.0f;
	__try {
		if(RsGlobal && RsGlobal->MaximumWidth > 0 && RsGlobal->MaximumHeight > 0){
			sw = (float)RsGlobal->MaximumWidth;
			sh = (float)RsGlobal->MaximumHeight;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		sw = 640.0f; sh = 448.0f;
	}
	if(l < -8.0f) l = -8.0f;
	if(lowY < -8.0f) lowY = -8.0f;
	if(r > sw + 8.0f) r = sw + 8.0f;
	if(highY > sh + 8.0f) highY = sh + 8.0f;
	if(!(r > l) || !(highY > lowY)) return false;
	// CRect memory layout: left, top(=high y), right, bottom(=low y).
	float rect[4] = { l, highY, r, lowY };
	RGBA col = color;
	bool ok = false;
	__try {
		g_styleDrawRect(rect, &col);
		ok = true;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	return ok;
}

// Clock writers: input hook / page-open / rebuild paths ONLY (never draw).
// rowY < 0 means "selected row unknown yet": the bar snaps and the next input
// sync fills prevRowY from the live cursor.
static void StyleClocks_OnPageOpen(DWORD nowMs, int rowY)
{
	DWORD t = (nowMs != 0) ? nowMs : 1; // 0 is reserved for "snap"
	g_styleClocks.pageMs = t;
	g_styleClocks.selMs = 0; // page change / rebuild snaps the bar (no cross-page slide)
	g_styleClocks.armedMs = 0;
	g_styleClocks.prevRowY = rowY;
	g_styleClocks.fromRowY = rowY;
	g_styleClocks.pageSerial = (g_styleClocks.pageSerial + 1) & 0x7FFFFFFF;
}

static void StyleClocks_OnRebuild(DWORD nowMs, int rowY)
{
	StyleClocks_OnPageOpen(nowMs, rowY);
}

static void StyleClocks_OnInput(DWORD nowMs, int rowY, bool armed)
{
	DWORD t = (nowMs != 0) ? nowMs : 1;
	if(rowY >= 0 && rowY != g_styleClocks.prevRowY){
		bool snap;
		if(g_styleClocks.prevRowY < 0){
			snap = true; // previous row unknown -> safe snap
		}else{
			int dy = rowY - g_styleClocks.prevRowY;
			if(dy < 0) dy = -dy;
			// Jump > 3 rows snaps (selMs=0 -> Style_ClockT returns 1.0).
			snap = (dy > kStyleSnapRowJump * kStyleRowPitch);
		}
		if(snap){
			g_styleClocks.selMs = 0;
			g_styleClocks.fromRowY = rowY;
		}else{
			g_styleClocks.fromRowY = g_styleClocks.prevRowY;
			g_styleClocks.selMs = t;
		}
		g_styleClocks.prevRowY = rowY;
	}
	// Armed fill clock: start on arm (or a fresh arm after expiry); clear on
	// disarm. Called only from input paths, so an elapsed clock on an armed
	// row means the 2 s confirm expired and this is a re-arm.
	if(armed){
		if(g_styleClocks.armedMs == 0 ||
		   Style_ClockElapsed(t, g_styleClocks.armedMs) >= kStyleArmedMs)
			g_styleClocks.armedMs = t;
	}else{
		g_styleClocks.armedMs = 0;
	}
}

// Clock readers: pure reads of GetTickCount + POD starts, no writes.
static float StyleClocks_SelT(DWORD nowMs)
{
	return Style_ClockT(nowMs, g_styleClocks.selMs, kStyleBarMs);
}

static float StyleClocks_PageT(DWORD nowMs)
{
	return Style_ClockT(nowMs, g_styleClocks.pageMs, kStylePageMs);
}

// Armed fill 0..1: unarmed -> 0; armed with no clock (zeroed statics / clock
// unavailable) snaps to 1 (solid) so the first frame is always correct.
static float StyleClocks_ArmedT(DWORD nowMs, bool armed)
{
	if(!armed) return 0.0f;
	if(g_styleClocks.armedMs == 0) return 1.0f;
	return Style_ClockT(nowMs, g_styleClocks.armedMs, kStyleArmedMs);
}

// Eased base-unit selection-bar Y from the slide start row to curRowY (pure
// read; snap when the clock is 0, the start row is unknown or t is NaN).
static float StyleClocks_BarY(DWORD nowMs, int curRowY)
{
	float cur = (float)curRowY;
	if(g_styleClocks.selMs == 0) return cur;
	int fromY = g_styleClocks.fromRowY;
	if(fromY < 0) return cur;
	float t = StyleClocks_SelT(nowMs);
	if(!(t == t)) return cur;
	if(t < 0.0f) t = 0.0f;
	if(t > 1.0f) t = 1.0f;
	float y = (float)fromY + (cur - (float)fromY) * t;
	if(!(y == y)) return cur;
	return y;
}

// V9 (D2): clamp the downward page-in slide so a base-unit content Y never
// passes its bottom limit (kStyleBackY=430 for row glyphs 430..448, or the
// 448 canvas for hairlines). Non-slide / NaN inputs return 0; slide is >= 0.
static float Style_ClampSlideY(float baseY, float slideY, float maxBaseY)
{
	if(!(slideY == slideY) || !(baseY == baseY)) return 0.0f;
	if(slideY <= 0.0f) return slideY;
	if(baseY + slideY > maxBaseY) slideY = maxBaseY - baseY;
	if(slideY < 0.0f) slideY = 0.0f;
	return slideY;
}

// ---- Style Spec v1 layout helpers (P1): type, bar+rail, hairline, text ----
// Role ids index kStyleType[] above (same order; bounds-clamped on use).
enum StyleTypeId : int {
	ST_EYEBROW = 0, ST_BUNDLE, ST_BUNDLE_SUB, ST_TITLE, ST_CRUMB,
	ST_GROUP, ST_DESC, ST_ROW, ST_VALUE, ST_MARKER, ST_ARMED, ST_FOOTER_NOTE
};

static const StyleTypeToken& Style_TypeToken(int id)
{
	if(id < 0) id = 0;
	if(id >= kStyleTypeCount) id = kStyleTypeCount - 1;
	return kStyleType[id];
}

// Apply a Style Spec v1 type token (face/scale/edge/drop/colour) to CFont.
// Caller sets orientation before PrintString. No heap/statics/Config writes.
static void Style_ApplyType(void* self, int typeId, RGBA colour)
{
	if(!self) return;
	const StyleTypeToken& t = Style_TypeToken(typeId);
	signed char edge = t.edge;
	if(edge <= 0) edge = kStyleTextEdgeFallback;
	g_fontSetStyle(t.face);
	g_fontSetScale(g_stretchX(self, t.scaleX), g_stretchY(self, t.scaleY));
	g_fontSetEdge(edge);
	g_fontSetDropColor(UiSkin_Pal().dropColor);
	g_fontSetColor(colour);
}

// 1 px vi-divider hairline at base Y (base-px weight), X 40..604.
// Drawn via Style_DrawRect (clamped, SEH-fenced, no state writes).
static void Style_DrawDivider(void* self, int yBase, float slideY = 0.0f, float alphaT = 1.0f)
{
	if(!self) return;
	const UiPalette& pal = UiSkin_Pal();
	// SA-classic: pre-V1 had no footer divider; skip draw (geometry unchanged).
	if(!UiSkin_IsV()) return;
	if(!(slideY == slideY)) slideY = 0.0f;
	float x0 = g_stretchX(self, (float)kStyleDividerX0);
	float x1 = g_stretchX(self, (float)kStyleDividerX1);
	float y0 = g_stretchY(self, (float)yBase + slideY);
	float y1 = g_stretchY(self, (float)(yBase + kStyleDividerH) + slideY);
	float h = y1 - y0;
	if(h < 1.0f) h = 1.0f; // never vanish on tiny scales
	if(x1 > x0) Style_DrawRect(x0, y0, x1 - x0, h, Style_ScaleAlpha(pal.divider, alphaT));
}

// Wide selected-row bar: vi-selected-bar at X=36..604, Y-3..Y+21 (24 base
// px, square corners) + 3 px rail at X=36/37/38 (vi-rail pink/coral/orange,
// one base px per band). rowY is the unstretched base row Y. `armed` selects
// the solid fill; P1 passes false (armed solid cream is V5). All rects are
// drawn before row text; SEH-fenced inside Style_DrawRect.
static void Style_DrawSelectionBar(void* self, float rowY, bool armed,
                                   float armedT = 0.0f, float alphaT = 1.0f)
{
	if(!self) return;
	if(!(rowY == rowY)) return; // NaN guard
	const UiPalette& pal = UiSkin_Pal();
	float bx0 = g_stretchX(self, (float)kStyleBarX0);
	float bx1 = g_stretchX(self, (float)kStyleBarX1);
	float by0 = g_stretchY(self, rowY - (float)kStyleBarYUp);
	// V3 defect D1: clamp the base bottom to the 448 canvas so the Back row at
	// Y=430 (base bottom 451) never clips at the canvas edge (427..448). The
	// spec bar height constant kStyleBarYDown stays 21 (static_assert == 24
	// with the 3 px top overlap); only the bar/rail bottom shrinks on a row
	// that would extend past the canvas.
	float baseBot = rowY + (float)kStyleBarYDown;
	if(baseBot > (float)kStyleCanvasH) baseBot = (float)kStyleCanvasH;
	if(baseBot < rowY - (float)kStyleBarYUp) baseBot = rowY - (float)kStyleBarYUp;
	float by1 = g_stretchY(self, baseBot);
	if(!(bx1 > bx0) || !(by1 > by0)) return;
	float bh = by1 - by0;
	if(!(bh > 0.0f)) return;
	// Armed confirm fill: 90 ms ease from vi-selected-bar to vi-selected-solid
	// (armedT is computed from the armed clock, snap 0/1 when unavailable).
	RGBA barCol = armed
		? Style_BlendColor(pal.selectedBar, pal.selectedSolid, armedT)
		: pal.selectedBar;
	barCol = Style_ScaleAlpha(barCol, alphaT);
	Style_DrawRect(bx0, by0, bx1 - bx0, bh, barCol);
	for(int i = 0; i < kStyleRailW && i < 3; i++){
		RGBA rc = Style_ScaleAlpha(pal.rail[i], alphaT);
		float rx0 = g_stretchX(self, (float)(kStyleRailX0 + i));
		float rx1 = g_stretchX(self, (float)(kStyleRailX0 + i + 1));
		if(rx1 > rx0)
			Style_DrawRect(rx0, by0, rx1 - rx0, bh, rc);
	}
}

// Bounded uppercase copy (ASCII a-z -> A-Z) for group headers; always NUL.
static void Style_UppercaseCopy(char* dst, int dstSize, const char* src)
{
	if(!dst || dstSize <= 0) return;
	dst[0] = '\0';
	if(!src || !src[0]) return;
	int i = 0;
	for(; i < dstSize - 1 && src[i]; i++){
		char c = src[i];
		if(c >= 'a' && c <= 'z') c = (char)(c - ('a' - 'A'));
		dst[i] = c;
	}
	dst[i] = '\0';
}

// U8: drawn-copy sanitizer for labels/values/descriptions. The game fonts map
// '+' to a hook glyph (fonts.dat), so every row string is copied through here
// before measurement/truncation: '+' becomes the word PLUS with single-space
// spacing ("Forward+" -> "Forward PLUS", "Vanilla+QoL" -> "Vanilla PLUS QoL").
// Bounded, always NUL-terminated, no heap/statics.
static void Style_SafeDrawnCopy(char* dst, int dstSize, const char* src)
{
	if(!dst || dstSize <= 0) return;
	dst[0] = '\0';
	if(!src || !src[0]) return;
	int o = 0;
	for(int i = 0; src[i] && o < dstSize - 1; i++){
		char c = src[i];
		if(c == '+'){
			if(o > 0 && dst[o - 1] != ' ' && o < dstSize - 1)
				dst[o++] = ' ';
			static const char kPlus[] = "PLUS";
			for(int k = 0; kPlus[k] && o < dstSize - 1; k++)
				dst[o++] = kPlus[k];
			char nx = src[i + 1];
			if(nx && nx != ' ' && nx != '+' && o < dstSize - 1)
				dst[o++] = ' ';
			continue;
		}
		dst[o++] = c;
	}
	dst[o] = '\0';
}

// Copy src into dst (size dstSize) so the rendered text fits maxWidth base
// px at scaleX; longer strings get an ASCII "..." tail (trailing spaces
// trimmed). Uses the current CFont state via Style_MeasureText (SEH-fenced,
// bounded estimate fallback). Always NUL-terminates; no heap/statics.
static void Style_TruncateToWidth(const char* src, char* dst, int dstSize, float maxWidth, float scaleX)
{
	if(!dst || dstSize <= 0) return;
	dst[0] = '\0';
	if(!src || !src[0] || !(maxWidth > 0.0f)) return;
	int cap = dstSize - 1;
	int len = Style_TextLenBounded(src, cap);
	if(len <= 0) return;
	float fullW = Style_MeasureText(src, cap, scaleX);
	if(fullW <= maxWidth){
		memcpy(dst, src, (size_t)len);
		dst[len] = '\0';
		return;
	}
	char tmp[128];
	int maxKeep = len;
	if(maxKeep > cap - 3) maxKeep = cap - 3;
	if(maxKeep > (int)sizeof(tmp) - 4) maxKeep = (int)sizeof(tmp) - 4;
	if(maxKeep < 0) maxKeep = 0;
	int lo = 0, hi = maxKeep;
	while(lo < hi){
		int mid = (lo + hi + 1) / 2;
		int k = mid;
		while(k > 0 && src[k - 1] == ' ') k--;
		memcpy(tmp, src, (size_t)k);
		tmp[k] = '.'; tmp[k + 1] = '.'; tmp[k + 2] = '.'; tmp[k + 3] = '\0';
		float w = Style_MeasureText(tmp, (int)sizeof(tmp), scaleX);
		if(w <= maxWidth) lo = mid;
		else hi = mid - 1;
	}
	int k = lo;
	while(k > 0 && src[k - 1] == ' ') k--;
	if(k <= 0){
		float ew = Style_MeasureText("...", 4, scaleX);
		if(ew <= maxWidth && dstSize > 3){
			dst[0] = '.'; dst[1] = '.'; dst[2] = '.'; dst[3] = '\0';
		}
		return;
	}
	if(k + 3 > cap) k = cap - 3;
	if(k < 0) k = 0;
	memcpy(dst, src, (size_t)k);
	dst[k] = '.'; dst[k + 1] = '.'; dst[k + 2] = '.'; dst[k + 3] = '\0';
}

// ---- page model ----------------------------------------------------------
enum PageType : unsigned char {
	PT_ROOT = 0,
	PT_CATEGORY = 1,
	PT_SECTION = 2,
	PT_PRESETS = 3,          // preset browser (paginated list, press-twice apply)
	PT_CHANGED = 4,          // changed-only virtual list
	PT_NAMED = 5             // named custom configs list (press-twice load)
};
struct PageState {
	unsigned char type;
	unsigned char cat;
	short section;
	short rowOffset;
	short parentItem; // item index on the parent page to select on pop
};
static PageState g_pageStack[16];
static int g_pageStackTop = 0;

enum ItemKind : unsigned char {
	IK_BACK = 0,
	IK_MORE,
	IK_OPEN_OVERLAY,
	IK_SAVE,
	IK_OPEN_CATEGORY,
	IK_OPEN_SECTION,
	IK_SETTING,
	IK_MESSAGE,      // disabled informational row (empty category state)
	IK_OPEN_PRESETS, // System tool -> PT_PRESETS
	IK_PRESET_ROW,   // one preset row in the browser (rowIndex = preset idx)
	IK_OPEN_CHANGED, // System tool -> PT_CHANGED
	IK_RESET_ALL,    // System tool: reset all changed rows (press-twice)
	IK_OPEN_NAMED,   // System tool -> PT_NAMED list
	IK_NAMED_ROW,    // one config file row in PT_NAMED (key = name copy)
	IK_NAMED_NEW,    // "New config (overlay)" -> opens overlay
	IK_RELOAD,       // System tool: Reload INI (reloadAllInis) + rebuild
	IK_GROUP,        // non-selectable group heading (vanilla SKIP 20)
	IK_DESC          // non-selectable section description row (slot 0 p1)
};
struct PageItem {
	unsigned char kind;
	unsigned char pad;
	short section;      // for OPEN_SECTION
	short rowIndex;     // registry row index for IK_SETTING, or next offset for MORE
	short cat;          // for OPEN_CATEGORY
	const char* label;  // static label for nav/action items (row label for IK_SETTING)
	const char* key;    // expected registry key for IK_SETTING (stale-index guard)
};

static PageItem g_items[12];
static int g_itemCount = 0;
// A4: owned per-slot label buffers (no heap, no retained transient pointer).
static char g_itemLabels[12][96];
// A11 (ch 82): first-open-per-section receipt bitmap (bounds-checked at use).
static bool s_sectionChecked[64];
// Bounded title + raw-page-name buffers (no heap, no retained pointer to a
// transient label). Title = "SkyGFX+" root or "SkyGFX+ - <name>"; raw name is
// what receipts call equals the old page name.
static char g_pageTitle[64];
static char g_pageName[48];

// M2: canonical SYSTEM category index from the shared MenuNav model (last of
// the 7 categories; matched by name, bounded). -1 when MenuNav is empty.
static int NativeToolsCat(void)
{
	int n = MenuNav_CategoryCount();
	if(n <= 0) return -1;
	for(int i = 0; i < n; i++){
		const char* nm = MenuNav_CategoryName(i);
		if(nm && strcmp(nm, "SYSTEM") == 0) return i;
	}
	return n - 1;
}

// ---- A4: preset press-twice confirm state (POD static only) ---------------
// No modal stack: arming is one bounded static record. Cleared on Back/ESC
// (pop/close), screen change/stale reset, row change and details open. The
// displayed arm state is derived from tick + state in draw (read-only).
struct PresetConfirmState {
	int   armed;
	int   idx;
	int   row;
	DWORD tick;
	char  name[48];
};
static PresetConfirmState s_presetConfirm = { 0, -1, -1, 0, { 0 } };

static void ClearPresetConfirm(void)
{
	memset(&s_presetConfirm, 0, sizeof(s_presetConfirm));
	s_presetConfirm.idx = -1;
	s_presetConfirm.row = -1;
}

static bool PresetConfirmArmed(int idx)
{
	if(!s_presetConfirm.armed || s_presetConfirm.idx != idx)
		return false;
	DWORD now = GetTickCount();
	if((DWORD)(now - s_presetConfirm.tick) > kPresetConfirmWindowMs)
		return false;
	return true;
}

static void PresetConfirmCheckRow(int item, const PageState* ps)
{
	if(!s_presetConfirm.armed)
		return;
	DWORD now = GetTickCount();
	if((DWORD)(now - s_presetConfirm.tick) > kPresetConfirmWindowMs){
		ClearPresetConfirm();
		return;
	}
	bool same = (ps && ps->type == PT_PRESETS && item == s_presetConfirm.row &&
	             item >= 0 && item < g_itemCount && item < 12 &&
	             g_items[item].kind == IK_PRESET_ROW &&
	             (int)g_items[item].rowIndex == s_presetConfirm.idx);
	if(!same)
		ClearPresetConfirm(); // row change or page left: timer resets
}

// ---- A5: reset press-twice confirm state (POD static only) ---------------
// No modal stack: arming is one bounded static record for the System
// "Reset all settings" row. Cleared on Back/ESC (pop/close), screen change/
// stale reset, page change, row change and any non-reset accept. Displayed
// arm state is derived from tick + state in draw.
enum ResetConfirmKind : unsigned char {
	RCK_NONE = 0,
	RCK_ALL
};
struct ResetConfirmState {
	int   armed;
	int   kind;
	int   target;     // always 0 (single Reset all row)
	int   item;       // item index on the page
	DWORD tick;
	char  token[48];
};
static ResetConfirmState s_resetConfirm = { 0, 0, 0, -1, 0, { 0 } };

static void ClearResetConfirm(void)
{
	memset(&s_resetConfirm, 0, sizeof(s_resetConfirm));
	s_resetConfirm.kind = RCK_NONE;
	s_resetConfirm.item = -1;
}

static unsigned char ResetKindForItem(unsigned char itemKind)
{
	return (itemKind == IK_RESET_ALL) ? (unsigned char)RCK_ALL : (unsigned char)RCK_NONE;
}

static bool IsResetConfirmItemKind(unsigned char itemKind)
{
	return ResetKindForItem(itemKind) != RCK_NONE;
}

static bool ResetConfirmArmed(int kind, int targetIdx, int itemIndex)
{
	if(!s_resetConfirm.armed || s_resetConfirm.kind != kind)
		return false;
	if(s_resetConfirm.target != targetIdx || s_resetConfirm.item != itemIndex)
		return false;
	DWORD now = GetTickCount();
	if((DWORD)(now - s_resetConfirm.tick) > kResetConfirmWindowMs)
		return false; // expired (draw stays read-only; input path clears it)
	return true;
}

static void ArmResetConfirm(int kind, int targetIdx, int itemIndex, const char* token)
{
	ClearResetConfirm();
	s_resetConfirm.armed = 1;
	s_resetConfirm.kind = kind;
	s_resetConfirm.target = targetIdx;
	s_resetConfirm.item = itemIndex;
	s_resetConfirm.tick = GetTickCount();
	s_resetConfirm.token[0] = '\0';
	if(token && token[0]){
		snprintf(s_resetConfirm.token, sizeof(s_resetConfirm.token), "%.44s", token);
		s_resetConfirm.token[sizeof(s_resetConfirm.token) - 1] = '\0';
	}
}

// ---- A13: named config press-twice confirm state (POD static only) --------
// Load-only press-twice confirm for PT_NAMED rows; cleared on Back/ESC,
// timeout, row/page change and any non-named accept.
enum NamedConfirmKind : unsigned char {
	NACK_NONE = 0,
	NACK_LOAD
};
struct NamedConfirmState {
	int   armed;
	int   kind;
	int   item;
	DWORD tick;
	char  name[64];
};
static NamedConfirmState s_namedConfirm = { 0, 0, -1, 0, { 0 } };
static char s_namedSelName[64] = { 0 };
static char s_namedItemNames[12][64];

static void ClearNamedConfirm(void)
{
	memset(&s_namedConfirm, 0, sizeof(s_namedConfirm));
	s_namedConfirm.kind = NACK_NONE;
	s_namedConfirm.item = -1;
}

static bool IsNamedConfirmItemKind(unsigned char itemKind)
{
	return itemKind == IK_NAMED_ROW;
}

static bool NamedConfirmArmed(int kind, int itemIndex)
{
	if(!s_namedConfirm.armed || s_namedConfirm.kind != kind)
		return false;
	if(s_namedConfirm.item != itemIndex)
		return false;
	if(s_namedConfirm.name[0] == '\0' || strcmp(s_namedConfirm.name, s_namedSelName) != 0)
		return false;
	DWORD now = GetTickCount();
	if((DWORD)(now - s_namedConfirm.tick) > kResetConfirmWindowMs)
		return false; // expired (draw stays read-only; input path clears it)
	return true;
}

static void ArmNamedConfirm(int kind, int itemIndex, const char* name)
{
	ClearNamedConfirm();
	s_namedConfirm.armed = 1;
	s_namedConfirm.kind = kind;
	s_namedConfirm.item = itemIndex;
	s_namedConfirm.tick = GetTickCount();
	s_namedConfirm.name[0] = '\0';
	if(name && name[0]){
		snprintf(s_namedConfirm.name, sizeof(s_namedConfirm.name), "%.63s", name);
		s_namedConfirm.name[sizeof(s_namedConfirm.name) - 1] = '\0';
	}
}

static void NamedConfirmCheckRow(int item, const PageState* ps)
{
	if(!s_namedConfirm.armed)
		return;
	DWORD now = GetTickCount();
	if((DWORD)(now - s_namedConfirm.tick) > kResetConfirmWindowMs){
		ClearNamedConfirm();
		return;
	}
	bool same = false;
	if(ps && ps->type == PT_NAMED && item == s_namedConfirm.item &&
	   item >= 0 && item < 12){
		const char* nm = s_namedItemNames[item];
		if(nm && nm[0] && strcmp(nm, s_namedConfirm.name) == 0)
			same = true;
	}
	if(!same)
		ClearNamedConfirm(); // row change or page left: timer resets
}

// Clear the armed reset when its window expired, the cursor moved or the
// page changed (same contract as the preset confirm).
static void ResetConfirmCheckRow(int item, const PageState* ps)
{
	if(!s_resetConfirm.armed)
		return;
	DWORD now = GetTickCount();
	if((DWORD)(now - s_resetConfirm.tick) > kResetConfirmWindowMs){
		ClearResetConfirm();
		return;
	}
	bool same = false;
	if(ps && ps->type == PT_CATEGORY && (int)ps->cat == NativeToolsCat())
		same = true;
	if(!same || item != s_resetConfirm.item)
		ClearResetConfirm();
}

static void RebuildPage(void);
static void ClearPageStack(void);
static void FormatRowValue(void* row, char* out, int outSize, bool* outReadOnly);

static void SetRootTitle(void)
{
	strncpy(g_pageTitle, kRootTitle, sizeof(g_pageTitle) - 1);
	g_pageTitle[sizeof(g_pageTitle) - 1] = '\0';
	strncpy(g_pageName, "ROOT", sizeof(g_pageName) - 1);
	g_pageName[sizeof(g_pageName) - 1] = '\0';
}

static void SetCrumbTitle(const char* name)
{
	if(!name || !name[0]) name = "?";
	strncpy(g_pageName, name, sizeof(g_pageName) - 1);
	g_pageName[sizeof(g_pageName) - 1] = '\0';
	snprintf(g_pageTitle, sizeof(g_pageTitle), "%s > %s", kRootTitle, g_pageName);
	g_pageTitle[sizeof(g_pageTitle) - 1] = '\0';
}

static NativeMenuScreen* ScreenAt(int screen)
{
	return (NativeMenuScreen*)(kAScreensBase + (DWORD)screen * kScreenStride);
}

static unsigned char CurrentScreenOf(void* self)
{
	if(!self) return 0xFF;
	return *(unsigned char*)((DWORD)self + kOffCurrentScreen);
}

static int CurrentItemOf(void* self)
{
	if(!self) return -1;
	return *(int*)((DWORD)self + kOffCurrentItem);
}

static bool MapLoadedOf(void* self)
{
	if(!self) return false;
	return *(unsigned char*)((DWORD)self + kOffMapLoaded) != 0;
}

static void NativeMenu_StepReceipt(const char* step, int a = 0, int b = 0);

static bool SafeWriteBytes(DWORD dst, const void* src, size_t size)
{
	if(!SafeReadableSpan(dst, size) || src == NULL || size == 0)
		return false;
	bool ok = false;
	__try {
		DWORD oldProt = 0;
		if(!VirtualProtect((void*)dst, size, PAGE_EXECUTE_READWRITE, &oldProt))
			return false;
		memcpy((void*)dst, src, size);
		DWORD tmp = 0;
		VirtualProtect((void*)dst, size, oldProt, &tmp);
		FlushInstructionCache(GetCurrentProcess(), (void*)dst, size);
		ok = true;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		NativeMenu_StepReceipt("SafeWriteBytes.seh", (int)dst, (int)size);
		ok = false;
	}
	return ok;
}

static void NativeMenu_StepReceipt(const char* step, int a, int b)
{
	// Durable crash breadcrumb: direct append+flush+close (no OS-buffer-only reliance).
	__try {
		char path[MAX_PATH];
		path[0] = '\0';
		if(asipath[0] != '\0'){
			_snprintf(path, sizeof(path), "%sskygfx_native_menu_trace.log", asipath);
			path[sizeof(path) - 1] = '\0';
		}else{
			strncpy(path, "skygfx_native_menu_trace.log", sizeof(path) - 1);
			path[sizeof(path) - 1] = '\0';
		}
		HANDLE h = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
			NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, NULL);
		if(h != INVALID_HANDLE_VALUE){
			char line[256];
			_snprintf(line, sizeof(line), "[NativeMenu][STEP] %s a=%d b=%d\r\n",
				step ? step : "?", a, b);
			line[sizeof(line) - 1] = '\0';
			DWORD len = (DWORD)strlen(line);
			DWORD w = 0;
			WriteFile(h, line, len, &w, NULL);
			FlushFileBuffers(h);
			CloseHandle(h);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
	// Also emit to normal log (write-through handle) for correlation.
	__try {
		dbglog("[NativeMenu][STEP] %s a=%d b=%d", step ? step : "?", a, b);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

static void InvalidateMenuOptionCache(void)
{
	// GetNumberOfMenuOptions caches by screen key; our page swaps row counts
	// on screen 4 and adds one row to screen 27, so the cache must be dropped.
	__try {
		if(SafeReadableSpan(kMenuOptionCacheKeyAddr, sizeof(int)))
			*(volatile int*)kMenuOptionCacheKeyAddr = -1;
		if(SafeReadableSpan(kMenuOptionCountAddr, sizeof(unsigned char)))
			*(volatile unsigned char*)kMenuOptionCountAddr = 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		NativeMenu_StepReceipt("InvalidateMenuOptionCache.seh", 0, 0);
	}
}

// A15 (ch 86 step 3): vanilla screen sanity — title "FEH_DIS" plus contiguous
// non-zero item action-type prefix terminated by zero slots (12-slot table,
// 0xE2 bytes). SEH-fenced, never writes. Used for both the live slot-4 screen
// (before backing it up) and the backup buffer (before restoring it).
static bool Slot4ScreenLooksSane(const NativeMenuScreen* scr)
{
	if(!scr) return false;
	bool sane = false;
	__try {
		if(!SafeReadableSpan((DWORD)scr, sizeof(NativeMenuScreen)))
			return false;
		if(memcmp(scr->m_szTitleName, "FEH_DIS", 7) != 0)
			return false;
		bool seenZero = false;
		int used = 0;
		for(int i = 0; i < 12; i++){
			if(scr->m_aItems[i].m_nActionType == 0){
				seenZero = true;
			} else {
				if(seenZero) return false; // non-zero slot after terminator
				used++;
			}
		}
		sane = (used >= 1);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		sane = false;
	}
	return sane;
}

// A15 (ch 86 step 3 / ch 95): never overwrite an existing valid backup; only
// back up the vanilla Display Setup screen (title FEH_DIS, sane layout) while
// no page is active. A refused/failed backup leaves s_slot4BackupValid false
// so OpenNativeRoot fails closed (slot 4 is never overwritten without one).
static void SaveSlot4Backup(void)
{
	if(g_pageActive)
		return; // page already live: keep the original backup
	if(s_slot4BackupValid && Slot4ScreenLooksSane((const NativeMenuScreen*)s_slot4Backup))
		return; // refuse to overwrite an existing valid backup
	if(!Slot4ScreenLooksSane((const NativeMenuScreen*)kScreenDisplayAddr)){
		if(dbglog_first("NativeMenu.slot4_backup_bad"))
			dbglog("[NativeMenu] slot4 backup valid=0 reason=layout");
		return;
	}
	__try {
		memcpy(s_slot4Backup, (void*)kScreenDisplayAddr, sizeof(NativeMenuScreen));
		s_slot4BackupValid = Slot4ScreenLooksSane((const NativeMenuScreen*)s_slot4Backup);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		s_slot4BackupValid = false;
	}
	if(!s_slot4BackupValid){
		if(dbglog_first("NativeMenu.slot4_backup_bad"))
			dbglog("[NativeMenu] slot4 backup valid=0 reason=copy");
		return;
	}
	if(dbglog_first("NativeMenu.slot4_backup"))
		dbglog("[NativeMenu] slot4 backup valid=1 title=FEH_DIS");
}

// A15 (ch 86 step 3/4): validates the backup title/terminators via
// SafeReadableSpan, writes via SafeWriteBytes, verifies byte equality,
// invalidates the menu option cache on every path, clears page activity/stack
// and logs ok=0 once (never throttled away) or ok=1 throttled on close.
static bool RestoreSlot4Backup(void)
{
	bool ok = false;
	if(!s_slot4BackupValid){
		InvalidateMenuOptionCache();
		if(dbglog_first("NativeMenu.slot4_restore_fail"))
			dbglog("[NativeMenu] slot4 restore ok=0 reason=no_backup");
		g_pageActive = false;
		ClearPageStack();
		return false;
	}
	if(!Slot4ScreenLooksSane((const NativeMenuScreen*)s_slot4Backup)){
		InvalidateMenuOptionCache();
		if(dbglog_first("NativeMenu.slot4_restore_fail"))
			dbglog("[NativeMenu] slot4 restore ok=0 reason=backup_invalid");
		g_pageActive = false;
		ClearPageStack();
		return false;
	}
	ok = SafeWriteBytes(kScreenDisplayAddr, s_slot4Backup, sizeof(NativeMenuScreen));
	if(ok){
		__try {
			ok = (SafeReadableSpan(kScreenDisplayAddr, sizeof(NativeMenuScreen)) &&
			      memcmp((const void*)kScreenDisplayAddr, s_slot4Backup, sizeof(NativeMenuScreen)) == 0);
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			ok = false;
		}
	}
	InvalidateMenuOptionCache(); // every restore path drops the option cache
	if(ok){
		if(dbglog_throttle("NativeMenu.slot4_restore_ok"))
			dbglog("[NativeMenu] slot4 restore ok=1 diff=0");
	} else {
		if(dbglog_first("NativeMenu.slot4_restore_fail"))
			dbglog("[NativeMenu] slot4 restore ok=0");
	}
	g_pageActive = false;
	ClearPageStack();
	return ok;
}

static PageState* CurPage(void)
{
	if(g_pageStackTop <= 0 || g_pageStackTop > 16) return NULL;
	return &g_pageStack[g_pageStackTop - 1];
}

// ---- A14: input state reset (open/pop/row change/Back/close) -------------
static void ResetRepeatState(void)
{
	g_repeatCount = 0;
	g_repeatLastTick = 0;
	g_repeatDir = 0;
	g_repeatItem = -1;
	g_repeatPageType = -1;
	g_repeatPageSection = -1;
	g_repeatStackTop = -1;
	g_repeatRowKey[0] = '\0';
	g_repeatReceiptStage = 0;
}

static void ResetInputState(void)
{
	g_lastEditTick = 0;
	ResetRepeatState();
	g_inputLastItem = -1;
	g_inputLastPageType = -1;
	g_inputLastPageSection = -1;
	g_inputLastStackTop = -1;
}

static void ClearPageStack(void)
{
	g_pageStackTop = 0;
	ClearPresetConfirm(); // A4: entering/leaving the page tree always disarms
	ClearResetConfirm();  // A5: same for the reset press-twice confirm
	ClearNamedConfirm();  // A13: same for the named-config press-twice confirm
	ResetInputState();    // A14: clear debounce/repeat on open/close/stale reset
}

static void PushPageState(const PageState& ps)
{
	if(g_pageStackTop >= 0 && g_pageStackTop < 16)
		g_pageStack[g_pageStackTop++] = ps;
	ResetInputState(); // A14: page open clears debounce/repeat state
	// V7 (P3): page open starts the 120 ms page-in; bar snaps (row unknown yet).
	StyleClocks_OnPageOpen(GetTickCount(), -1);
}

static bool PopPageState(short* outParentItem)
{
	if(g_pageStackTop <= 1){
		g_pageStackTop = 0;
		ResetInputState(); // A14: Back at root
		return false;
	}
	const PageState& top = g_pageStack[g_pageStackTop - 1];
	if(outParentItem)
		*outParentItem = top.parentItem;
	g_pageStackTop--;
	ClearPresetConfirm(); // A4: Back/ESC pop disarms the preset confirm
	ClearResetConfirm();  // A5: Back/ESC pop disarms the reset confirm too
	ClearNamedConfirm();  // A13: and the named-config confirm
	ResetInputState();    // A14: Back/ESC pop clears debounce/repeat state
	// V7 (P3): page pop is a page open of the parent -> page-in + bar snap.
	StyleClocks_OnPageOpen(GetTickCount(), -1);
	return true;
}

// Clamp a cursor index into the current page (stale item guard).
static int ClampItemIndex(int item)
{
	if(g_itemCount <= 0) return 0;
	if(item < 0) return 0;
	if(item >= g_itemCount) return g_itemCount - 1;
	return item;
}

// ---- A15 (ch 86 step 1): page staleness token -----------------------------
// Captured at every RebuildPage; draw/input/switch compare it against the live
// config pointer, registry row count, section count and config slot. All
// reads are SEH-fenced and bounded; no heap, no Config/INI write.
static void CapturePageToken(void)
{
	__try {
		g_pageConfig = (const void*)config;
		g_pageRowCountAtBuild = NativeBridge_RowCount();
		g_pageSectionCountAtBuild = NativeBridge_SectionCount();
		g_pageConfigSlotAtBuild = currentConfig;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_pageConfig = (const void*)config;
		g_pageRowCountAtBuild = -1;
		g_pageSectionCountAtBuild = -1;
		g_pageConfigSlotAtBuild = -1;
	}
}

// 0 none, 1 config, 2 rows, 3 sections, 4 slot. A registry fault returns 0 so
// the hook never loops on a persistent fault.
static int PageTokenReason(void)
{
	int reason = 0;
	__try {
		if((const void*)config != g_pageConfig){
			reason = 1;
		} else {
			int liveRows = NativeBridge_RowCount();
			int liveSecs = NativeBridge_SectionCount();
			if(liveRows >= 0 && liveRows != g_pageRowCountAtBuild)
				reason = 2;
			else if(liveSecs >= 0 && liveSecs != g_pageSectionCountAtBuild)
				reason = 3;
			else if(currentConfig != g_pageConfigSlotAtBuild)
				reason = 4;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		reason = 0;
	}
	return reason;
}

static const char* PageTokenReasonName(int reason)
{
	switch(reason){
	case 1: return "config";
	case 2: return "rows";
	case 3: return "sections";
	case 4: return "slot";
	default: return "?";
	}
}

// A section/category that vanished from the live tables collapses the stack
// to ROOT (safe page) so no stale section index can be drawn or accepted.
static void ValidatePageStackForLiveTables(void)
{
	int top = g_pageStackTop;
	if(top <= 0) return;
	if(top > 16) top = 16;
	int secCount = NativeBridge_SectionCount();
	bool gone = false;
	for(int i = 0; i < top; i++){
		const PageState& e = g_pageStack[i];
		if(e.type == PT_SECTION){
			if(secCount <= 0 || e.section < 0 || e.section >= secCount){ gone = true; break; }
		} else if(e.type == PT_CATEGORY){
			int catCount = MenuNav_CategoryCount();
			if(catCount <= 0 || (int)e.cat < 0 || (int)e.cat >= catCount){ gone = true; break; }
		}
	}
	if(!gone) return;
	g_pageStackTop = 0;
	PageState root;
	memset(&root, 0, sizeof(root));
	root.type = PT_ROOT;
	root.section = -1;
	root.parentItem = 0;
	PushPageState(root);
}

// A15 (ch 86 step 1): compare token; on change clear transient confirm state,
// validate the stack against live tables, rebuild the current page in place,
// emit a bounded change-only receipt and return true (callers clamp cursor).
static bool EnsurePageFresh(void)
{
	int reason = PageTokenReason();
	if(reason == 0) return false;
	ClearPresetConfirm();
	ClearResetConfirm();
	ClearNamedConfirm();
	ResetInputState();
	__try { ValidatePageStackForLiveTables(); }
	__except(EXCEPTION_EXECUTE_HANDLER) {}
	RebuildPage();
	if(dbglog_throttle("NativeMenu.page_rebuild"))
		dbglog("[NativeMenu] page rebuild reason=%s", PageTokenReasonName(reason));
	return true;
}

// Bounded breadcrumb string for the page-open receipt: names of the current
// page stack joined by '>', consecutive duplicate pages collapsed (More pages
// push a copy of the same category/section state). Never exceeds outSize-1.
static void BuildCrumbs(char* out, int outSize)
{
	if(!out || outSize <= 0) return;
	out[0] = '\0';
	int used = 0;
	PageState prev;
	memset(&prev, 0, sizeof(prev));
	bool havePrev = false;
	for(int i = 0; i < g_pageStackTop && i < 16; i++){
		const PageState& ps = g_pageStack[i];
		if(havePrev && ps.type == prev.type && ps.cat == prev.cat &&
		   ps.section == prev.section)
			continue; // duplicate pushed by a More page
		const char* seg = NULL;
		if(ps.type == PT_ROOT){
			seg = kRootTitle;
		} else if(ps.type == PT_CATEGORY){
			int cat = (int)ps.cat;
			int catCount = MenuNav_CategoryCount();
			if(cat < 0 || cat >= catCount) cat = 0;
			seg = MenuNav_CategoryName(cat);
		} else if(ps.type == PT_SECTION){
			int sec = ps.section;
			int sc = NativeBridge_SectionCount();
			if(sc > 0 && (sec < 0 || sec >= sc)) sec = 0;
			seg = NativeBridge_SectionLabel(sec);
		} else if(ps.type == PT_PRESETS){
			seg = "Presets";
		} else if(ps.type == PT_CHANGED){
			seg = "Changed";
		} else if(ps.type == PT_NAMED){
			seg = "Named configs";
		}
		if(!seg || !seg[0]) seg = "?";
		if(used > 0 && used < outSize - 1){
			out[used++] = '>';
			out[used] = '\0';
		}
		int room = outSize - used;
		if(room > 1){
			strncpy(out + used, seg, (size_t)(room - 1));
			out[used + room - 1] = '\0';
			used = (int)strlen(out);
		} else {
			break;
		}
		prev = ps;
		havePrev = true;
	}
	out[outSize - 1] = '\0';
}

static void AddItem(ItemKind kind, const char* label, short section = -1, short rowIndex = -1, short cat = -1, const char* key = NULL)
{
	if(g_itemCount < 0 || g_itemCount >= 12) return;
	PageItem& it = g_items[g_itemCount++];
	it.kind = (unsigned char)kind;
	it.pad = 0;
	it.section = section;
	it.rowIndex = rowIndex;
	it.cat = cat;
	it.label = label;
	it.key = key;
}

// ---- A4: presets browser (press-twice apply in the list) ------------------
// Preset browser list: all presets in shipped order, paginated 10 per page
// with More + Back when more than 11 remain. Row text shows the preset summary
// (building / vehicle / colour filter) and a " (current)" marker; Accept on a
// row arms and a second Accept within kPresetConfirmWindowMs applies. Names /
// summaries come from the bridge (preset subsystem remains the owner).
static void BuildPresetListItems(const PageState* ps)
{
	SetCrumbTitle("Presets");
	int count = NativeBridge_PresetCount();
	if(count < 0 || count > 64) count = 0;
	int offset = ps ? ps->rowOffset : 0;
	if(offset < 0) offset = 0;
	if(count > 0 && offset >= count) offset = 0;
	int remaining = count - offset;
	if(remaining < 0) remaining = 0;
	bool needMore = remaining > 11;
	int maxRows = needMore ? 10 : 11;
	int end = offset + maxRows;
	if(end > count) end = count;
	int tc = NativeToolsCat();
	if(tc < 0) tc = 0;

	int curPreset = -1;
	__try { curPreset = config ? config->preset : -1; } __except(EXCEPTION_EXECUTE_HANDLER) { curPreset = -1; }

	for(int i = offset; i < end && g_itemCount < 11; i++){
		const char* nm = "?";
		__try {
			const char* n = NativeBridge_PresetName(i);
			if(n && n[0]) nm = n;
		} __except(EXCEPTION_EXECUTE_HANDLER) { nm = "?"; }
		if(g_itemCount < 0 || g_itemCount >= 12) break;
		char bBuf[32]; bBuf[0] = '\0';
		char vBuf[32]; vBuf[0] = '\0';
		char fBuf[32]; fBuf[0] = '\0';
		int grade = 0, ssao = 0, trails = 0;
		int have = 0;
		__try {
			have = NativeBridge_PresetSummary(i, bBuf, (int)sizeof(bBuf),
				vBuf, (int)sizeof(vBuf), fBuf, (int)sizeof(fBuf),
				&grade, &ssao, &trails);
		} __except(EXCEPTION_EXECUTE_HANDLER) { have = 0; }
		char sumBuf[64];
		sumBuf[0] = '\0';
		if(have){
			snprintf(sumBuf, sizeof(sumBuf), "%.12s/%.12s/%.12s",
				bBuf[0] ? bBuf : "?", vBuf[0] ? vBuf : "?", fBuf[0] ? fBuf : "?");
			sumBuf[sizeof(sumBuf) - 1] = '\0';
		}
		char* dst = g_itemLabels[g_itemCount];
		const char* curMark = (i == curPreset) ? " (current)" : "";
		if(sumBuf[0])
			snprintf(dst, 96, "%.20s%s - %s", nm, curMark, sumBuf);
		else
			snprintf(dst, 96, "%.60s%s", nm, curMark);
		dst[95] = '\0';
		AddItem(IK_PRESET_ROW, dst, -1, (short)i, (short)tc, NULL);
	}
	if(end < count)
		AddItem(IK_MORE, "More >", -1, (short)end, (short)tc, NULL);
	if(count <= 0)
		AddItem(IK_MESSAGE, "No presets available");
	AddItem(IK_BACK, "Back");
}

// ---- owned label slot helper (A5 / ch 76) --------------------------------
// Owned label slot for the next item (g_itemLabels[g_itemCount]); refuses
// when adding one more item would leave less than `reserve` slots free so
// Back (and any other reserved row) always fits. No heap.
static char* PrepareOwnedLabel(int reserve)
{
	if(g_itemCount < 0 || g_itemCount + reserve >= 12)
		return NULL;
	char* dst = g_itemLabels[g_itemCount];
	dst[0] = '\0';
	return dst;
}


// ---- A6: Changed-only page (ch 77) ---------------------------------------
// Virtual list over the bridge's bounded changed-row enumeration
// (GetCoverageRows identity: deduped by key, so the 40 duplicated keys show
// once — feature-parity.md:128-138). Each entry is a normal IK_SETTING row
// labelled "<Section>: <label>": L/R edits inline, Accept applies a single
// +1 inline edit (same guards). Paginated 10/More + Back; rows without a parser
// default count as changed (RowIsChanged semantics, menu_rows.cpp:583-588)
// and the page description says so. Built only from RebuildPage (never from
// draw); receipt throttled (page open, ch 93). Fixed static index array, no
// heap, every access bounded/SEH-fenced.
static int s_changedIdx[512];
static void BuildChangedItems(const PageState* ps)
{
	const int cap = (int)(sizeof(s_changedIdx) / sizeof(s_changedIdx[0]));
	SetCrumbTitle("Modified");
	int total = 0;
	__try { total = NativeBridge_ChangedRows(s_changedIdx, cap); }
	__except(EXCEPTION_EXECUTE_HANDLER) { total = 0; }
	if(total < 0) total = 0;
	if(total > cap) total = cap; // bounded enumeration: 512 changed rows max
	snprintf(g_pageTitle, sizeof(g_pageTitle), "%s > Modified (%d)", kRootTitle, total);
	g_pageTitle[sizeof(g_pageTitle) - 1] = '\0';
	if(dbglog_throttle("NativeMenu.changed_page"))
		dbglog("[NativeMenu] changed page rows=%d", total);

	int offset = ps ? (int)ps->rowOffset : 0;
	if(offset < 0) offset = 0;
	if(total > 0 && offset >= total) offset = 0;
	int remaining = total - offset;
	if(remaining < 0) remaining = 0;
	bool needMore = remaining > 11;
	int maxRows = needMore ? 10 : 11;
	int end = offset + maxRows;
	if(end > total) end = total;

	int next = offset;
	for(int i = offset; i < end && g_itemCount < 11; i++){
		next = i + 1;
		int regIdx = s_changedIdx[i];
		if(regIdx < 0 || regIdx > 32767) continue;
		void* row = NULL;
		__try { row = NativeBridge_RowAt(regIdx); } __except(EXCEPTION_EXECUTE_HANDLER) { row = NULL; }
		if(!row) continue;
		const char* key = NULL;
		const char* rlabel = NULL;
		const char* tab = NULL;
		const char* secLabel = NULL;
		int secIdx = -1;
		int haveData = 0;
		__try {
			key = NativeBridge_RowKey(row);
			rlabel = NativeBridge_RowLabel(row);
			tab = NativeBridge_RowTab(row);
			int sc = NativeBridge_SectionCount();
			if(sc > 64) sc = 64;
			for(int s = 0; s < sc && tab && tab[0]; s++){
				const char* sid = NativeBridge_SectionId(s);
				if(sid && strcmp(sid, tab) == 0){
					secIdx = s;
					secLabel = NativeBridge_SectionLabel(s);
					break;
				}
			}
			haveData = 1;
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			haveData = 0;
		}
		if(!haveData || !key || !key[0]) continue;
		if(NativeMenu_RowHiddenBySkinKey(key)) continue;
		const char* secl = (secLabel && secLabel[0]) ? secLabel : ((tab && tab[0]) ? tab : "General");
		const char* lbl = (rlabel && rlabel[0]) ? rlabel : key;
		char* dst = PrepareOwnedLabel(needMore ? 2 : 1);
		if(!dst) break;
		snprintf(dst, 96, "%.24s: %.66s", secl, lbl);
		dst[95] = '\0';
		AddItem(IK_SETTING, dst, (short)secIdx, (short)regIdx, -1, key);
	}
	if(next < total)
		AddItem(IK_MORE, "More >", -1, (short)next, (short)(NativeToolsCat() < 0 ? 0 : NativeToolsCat()), NULL);
	if(total <= 0){
		AddItem(IK_MESSAGE, "No settings modified from defaults");
		if(g_itemCount < 11)
			AddItem(IK_MESSAGE, "Settings without a default count as modified");
	} else if(next >= total && g_itemCount < 11){
		// Page description (last page, room available): default-less rows
		// always count as changed.
		AddItem(IK_MESSAGE, "Settings without a default count as modified");
	}
	AddItem(IK_BACK, "Back");
}

// ---- A13: named custom configs (ch 84) ------------------------------------
// Bounded list of configs\*.ini names from the bridge (cap 32, fixed static
// arrays, no heap; refreshed on page build only, never per frame). Layout:
// row 0 "New config (overlay)" (opens the overlay for name input/create),
// then existing configs paginated 10/More+Back (9 per page when More shows),
// never Y>430. Accept on a config row arms, second Accept within 2 s loads.
// Traversal/invalid names are rejected by the shared validator in the bridge
// and re-checked before every action.
static void BuildNamedItems(const PageState* ps)
{
	SetCrumbTitle("Custom configs");
	int count = 0;
	__try { count = NativeBridge_CfgListRefresh(); }
	__except(EXCEPTION_EXECUTE_HANDLER) { count = 0; }
	if(count < 0) count = 0;
	if(count > 32) count = 32;
	if(dbglog_throttle("NativeMenu.config_list"))
		dbglog("[NativeMenu] config list count=%d", count);

	int offset = ps ? (int)ps->rowOffset : 0;
	if(offset < 0) offset = 0;
	if(count > 0 && offset >= count) offset = 0;
	int remaining = count - offset;
	if(remaining < 0) remaining = 0;
	// 1 fixed "New" row + configs + optional More + Back <= 12 items.
	bool needMore = remaining > 10;
	int maxRows = needMore ? 9 : 10;
	int end = offset + maxRows;
	if(end > count) end = count;
	int tc = NativeToolsCat();
	if(tc < 0) tc = 0;

	AddItem(IK_NAMED_NEW, "New config (overlay)", -1, -1, (short)tc, NULL);
	for(int i = offset; i < end && g_itemCount < 11; i++){
		const char* nm = NULL;
		__try { nm = NativeBridge_CfgNameAt(i); }
		__except(EXCEPTION_EXECUTE_HANDLER) { nm = NULL; }
		if(!nm || !nm[0]) continue;
		int valid = 0;
		__try { valid = NativeBridge_CfgNameIsValid(nm) ? 1 : 0; }
		__except(EXCEPTION_EXECUTE_HANDLER) { valid = 0; }
		if(!valid) continue; // invalid listed name: never shown
		int slot = g_itemCount;
		if(slot < 0 || slot >= 12) break;
		char* dst = PrepareOwnedLabel(needMore ? 2 : 1);
		if(!dst) break;
		snprintf(dst, 96, "%.60s", nm);
		dst[95] = '\0';
		snprintf(s_namedItemNames[slot], sizeof(s_namedItemNames[slot]), "%s", nm);
		s_namedItemNames[slot][sizeof(s_namedItemNames[slot]) - 1] = '\0';
		AddItem(IK_NAMED_ROW, dst, -1, (short)i, (short)tc, s_namedItemNames[slot]);
	}
	if(end < count)
		AddItem(IK_MORE, "More >", -1, (short)end, (short)tc, NULL);
	if(count <= 0)
		AddItem(IK_MESSAGE, "(no saved configs)");
	AddItem(IK_BACK, "Back");
}

static int RowY(int idx)
{
	if(idx < 0) idx = 0;
	if(idx > 11) idx = 11; // never exceed Y=430 (12-slot geometry)
	return kRowFirstY + idx * kRowStepY;
}

static bool RowTabMatches(void* row, const char* tab)
{
	if(!row || !tab || !tab[0])
		return false;
	const char* rt = NativeBridge_RowTab(row);
	return rt && strcmp(rt, tab) == 0;
}

static void* ResolvePageRow(const PageItem& pi)
{
	if(pi.kind != IK_SETTING)
		return NULL;
	void* row = NativeBridge_RowAt((int)pi.rowIndex);
	if(!row)
		return NULL;
	const char* key = NativeBridge_RowKey(row);
	if(pi.key && (!key || strcmp(pi.key, key) != 0))
		return NULL; // registry changed under us
	return row;
}

// ---- A12 (ch 83): group headers + section description helpers ------------
// Non-selectable page kinds: drawn dim with no value/arrow, never editable,
// never accept/dispatch (vanilla Up/Down skip them via action 20 SKIP).
static bool IsNonSelectableItemKind(unsigned char kind)
{
	return kind == IK_GROUP || kind == IK_DESC;
}

static int FirstSelectableItemIndex(void)
{
	int n = g_itemCount;
	if(n > 12) n = 12;
	for(int i = 0; i < n; i++){
		if(!IsNonSelectableItemKind(g_items[i].kind))
			return i;
	}
	return 0;
}

// Copy src into dst (capacity n) with at most maxChars characters; when the
// source is longer the tail is replaced by "...". ASCII-safe, bounded, NUL.
// Bounded length comes from Style_TextLenBounded (the one copy in this TU).
static void CopyTrimmedEllipsis(char* dst, int n, const char* src, int maxChars)
{
	if(!dst || n <= 0) return;
	dst[0] = '\0';
	if(!src || !src[0] || maxChars <= 0) return;
	if(n - 1 < maxChars) maxChars = n - 1;
	if(maxChars <= 0) return;
	int len = Style_TextLenBounded(src, maxChars + 1);
	if(len <= maxChars){
		for(int i = 0; i < len; i++) dst[i] = src[i];
		dst[len] = '\0';
		return;
	}
	if(maxChars <= 3){
		for(int i = 0; i < maxChars; i++) dst[i] = '.';
		dst[maxChars] = '\0';
		return;
	}
	int keep = maxChars - 3;
	while(keep > 0 && src[keep - 1] == ' ') keep--;
	for(int i = 0; i < keep; i++) dst[i] = src[i];
	dst[keep] = '.';
	dst[keep + 1] = '.';
	dst[keep + 2] = '.';
	dst[keep + 3] = '\0';
}

// Section description row text (ch 83 step 3/4): single row, <=60 chars,
// trimmed with ellipsis; when the section switch is OFF the exact hint
// "off: settings remain editable" is appended (with a bounded "(OFF)" tag).
static const int kDescRowMaxChars = 60;
static void BuildSectionDescText(char* dst, int n, const char* desc, int isOff)
{
	if(!dst || n <= 0) return;
	dst[0] = '\0';
	static const char kOffHint[] = " - off: settings remain editable [OFF]";
	char base[kDescRowMaxChars + 1];
	base[0] = '\0';
	int budget = kDescRowMaxChars;
	if(isOff){
		int hlen = Style_TextLenBounded(kOffHint, 64);
		budget = kDescRowMaxChars - hlen;
		if(budget < 0) budget = 0;
	}
	if(desc && desc[0] && budget > 0)
		CopyTrimmedEllipsis(base, (int)sizeof(base), desc, budget);
	if(isOff){
		if(base[0])
			snprintf(dst, (size_t)n, "%s%s", base, kOffHint);
		else
			snprintf(dst, (size_t)n, "%s", kOffHint + 1); // drop leading space
	} else {
		snprintf(dst, (size_t)n, "%s", base);
	}
	dst[n - 1] = '\0';
}

// Row group name (SettingRow::grp) through the bridge; NULL-safe, SEH-fenced.
static const char* RowGroupOf(void* row)
{
	if(!row) return NULL;
	const char* g = NULL;
	__try { g = NativeBridge_RowGroup(row); }
	__except(EXCEPTION_EXECUTE_HANDLER) { g = NULL; }
	return g;
}

static bool SameRowGroup(const char* a, const char* b)
{
	if(!a) a = "";
	if(!b) b = "";
	return strncmp(a, b, 48) == 0; // bounded compare (group names are short literals)
}

// A17 (ch 88 step 7): section check wave mapping. Wave 1 = Main, General,
// SMAA, SSAO, DOF, Bloom, Motion blur, God rays, Sun shafts, Height fog.
// A18 (ch 89 step 7): wave 2 = Tonemap, Film grain, Colour filter, GTA IV,
// SSS, Radiosity, Pipe chain, VCS trails, Water, Clouds.
// A19 (ch 90 step 8): wave 3 = Buildings, Vehicle, Vegetation, Lighting,
// Lighting & Sky, Peds, Shadows, Advanced, Shields (final 29).
// Unlisted sections (Race & World, index 29) keep the legacy A11 receipt
// shape without a wave field. Derived from the frozen s_menuSections[] index
// instead of a second 29-entry id table (0..9 -> 1, 10..19 -> 2, 20..28 -> 3).
static int SectionWaveForIndex(int idx)
{
	if(idx < 0 || idx > 28) return 0;
	return idx / 10 + 1;
}

// A17 (ch 88 step 7): page count computed with the PT_SECTION builder's own
// pagination rule (10 content + More while >11 entries remain, final page
// takes up to 11 + Back). Bounded loop; 0 entries = 0 pages. Fixes the A11
// off-by-one for entry counts equal to 1 mod 10 above 11 (General has 31
// entries = 3 pages: 10 + 10 + 11).
static int CountSectionPages(int totalEntries)
{
	if(totalEntries <= 0) return 0;
	int pages = 0;
	int offset = 0;
	while(offset < totalEntries && pages < 64){
		int remaining = totalEntries - offset;
		bool needMore = remaining > 11;
		int take = needMore ? 10 : remaining;
		if(take <= 0) break;
		offset += take;
		pages++;
	}
	return pages > 0 ? pages : 1;
}

static void BuildRootItems(void)
{
	// Root = 7 MenuNav categories + Back (8 rows; 12-slot safe).
	int catCount = MenuNav_CategoryCount();
	if(catCount < 0) catCount = 0;
	if(catCount > 11) catCount = 11;
	for(int i = 0; i < catCount; i++){
		const char* nm = MenuNav_CategoryName(i);
		AddItem(IK_OPEN_CATEGORY, (nm && nm[0]) ? nm : "?", -1, -1, (short)i, NULL);
	}
	AddItem(IK_BACK, "Back");
}

// SYSTEM tools: 7 rows in the canonical order (sections are added before
// these by the category builder; 4 sections + 7 tools + Back = 12 = 12-slot budget).
static void AddSystemToolRows(void)
{
	struct ToolRow { ItemKind kind; const char* label; };
	static const ToolRow kTools[] = {
		{ IK_OPEN_PRESETS, "Presets" },
		{ IK_OPEN_NAMED,   "Custom configs" },
		{ IK_OPEN_CHANGED, "Modified settings" },
		{ IK_RESET_ALL,    "Reset all settings" },
		{ IK_SAVE,         "Save settings" },
		{ IK_RELOAD,       "Reload settings" },
		{ IK_OPEN_OVERLAY,"Advanced editor" }
	};
	for(int i = 0; i < (int)(sizeof(kTools) / sizeof(kTools[0])); i++){
		if(g_itemCount >= 11) break; // reserve slot 11 for Back
		AddItem(kTools[i].kind, kTools[i].label);
	}
}

static void BuildCurrentPageItems(void)
{
	g_itemCount = 0;
	SetRootTitle();

	PageState* ps = CurPage();
	if(!ps){
		BuildRootItems();
		return;
	}

	if(ps->type == PT_ROOT){
		BuildRootItems();
		return;
	}

	if(ps->type == PT_CATEGORY){
		int cat = (int)ps->cat;
		int catCount = MenuNav_CategoryCount();
		if(catCount <= 0) catCount = 1;
		if(cat < 0 || cat >= catCount) cat = 0;
		const char* cname = MenuNav_CategoryName(cat);
		SetCrumbTitle((cname && cname[0]) ? cname : "?");
		const int secCount = NativeBridge_SectionCount();
		const int memberCount = MenuNav_CategorySectionCount(cat);
		for(int i = 0; i < memberCount && g_itemCount < 11; i++){
			int secIdx = MenuNav_CategorySectionIndex(cat, i);
			if(secIdx < 0 || secIdx >= secCount) continue; // bounds: never emit a bad index
			const char* label = NativeBridge_SectionLabel(secIdx);
			const char* shown = (label && label[0]) ? label : "?";
			// A12: sw>=0 and off -> append " (OFF)" to the section link; the
			// section stays fully selectable. Reserve room for Back (no More on
			// category pages: max 9 sections fit one page).
			char* dst = PrepareOwnedLabel(1);
			if(dst){
				int hasSw = NativeBridge_SectionHasSwitch(secIdx);
				int on = hasSw ? NativeBridge_SectionSwitchOn(secIdx) : 1;
				if(hasSw && !on)
					snprintf(dst, 96, "%.64s (OFF)", shown);
				else
					snprintf(dst, 96, "%.80s", shown);
				dst[95] = '\0';
				shown = dst;
			}
			AddItem(IK_OPEN_SECTION, shown, (short)secIdx, -1, (short)cat, NULL);
		}
		if(cat == NativeToolsCat())
			AddSystemToolRows();
		if(g_itemCount == 0)
			AddItem(IK_MESSAGE, "No entries yet"); // empty category: disabled message
		AddItem(IK_BACK, "Back");
		return;
	}

	// A4: presets browser (press-twice apply in the list)
	if(ps->type == PT_PRESETS){
		BuildPresetListItems(ps);
		return;
	}
	// A6: changed-only virtual list (ch 77)
	if(ps->type == PT_CHANGED){
		BuildChangedItems(ps);
		return;
	}
	// A13: named custom configs list (press-twice load)
	if(ps->type == PT_NAMED){
		BuildNamedItems(ps);
		return;
	}

	// PT_SECTION
	int secIdx = ps->section;
	int secCount = NativeBridge_SectionCount();
	if(secCount <= 0 || secIdx < 0 || secIdx >= secCount) secIdx = 0;
	const char* sid = NativeBridge_SectionId(secIdx);
	const char* slabel = NativeBridge_SectionLabel(secIdx);
	const int hasSw = NativeBridge_SectionHasSwitch(secIdx);
	const int swOn = hasSw ? NativeBridge_SectionSwitchOn(secIdx) : 1;
	const bool secOff = (hasSw != 0 && swOn == 0);
	const char* sdesc = NativeBridge_SectionDesc(secIdx);
	const bool hasDesc = (sdesc && sdesc[0]) || secOff;
	// A12 (ch 83 step 4): off sections append " (OFF)" to the title; the page
	// stays fully selectable and rows stay editable.
	if(secOff){
		char tbuf[64];
		snprintf(tbuf, sizeof(tbuf), "%.44s (OFF)", (slabel && slabel[0]) ? slabel : "Section");
		tbuf[sizeof(tbuf) - 1] = '\0';
		SetCrumbTitle(tbuf);
	} else {
		SetCrumbTitle((slabel && slabel[0]) ? slabel : "Section");
	}

	int rowCount = NativeBridge_RowCount();
	int total = 0;   // setting rows on this section (A11 receipt field)
	int groups = 0;  // A12: group headers across the whole section
	{
		const char* prevGrp = "";
		for(int i = 0; i < rowCount; i++){
			void* row = NativeBridge_RowAt(i);
			if(!row || !RowTabMatches(row, sid)) continue;
			{
				const char* rkey = NULL;
				__try { rkey = NativeBridge_RowKey(row); } __except(EXCEPTION_EXECUTE_HANDLER) { rkey = NULL; }
				if(NativeMenu_RowHiddenBySkinKey(rkey)) continue;
			}
			// A10 (ch 81 step 1): sync any PresetChoice combo owned by a row on
			// this section page BEFORE the page is built (same sync ImGui runs
			// before drawing each combo; the dispatcher ignores non-choice keys).
			if(NativeBridge_RowEditKind(row) == MERK_ENUM)
				NativeBridge_RowSyncChoice(row);
			const char* g = RowGroupOf(row);
			if(g && g[0]){
				if(!SameRowGroup(g, prevGrp)) groups++;
				prevGrp = g;
			} else {
				prevGrp = "";
			}
			total++;
		}
	}
	// A12 (ch 83 steps 2-3): virtual entry stream = [desc on page 1] + per
	// row [group header when grp changes] + row. Headers/desc count against
	// the 12-slot budget and paginate like content rows.
	const int totalEntries = (hasDesc ? 1 : 0) + total + groups;
	int offset = ps->rowOffset;
	if(offset < 0) offset = 0;
	if(totalEntries > 0 && offset >= totalEntries) offset = 0;

	// A12 (ch 83 step 7) bounded throttled page-open receipt (page 1 only).
	if(offset == 0 && dbglog_throttle("NativeMenu.section")){
		char nm[48];
		nm[0] = '\0';
		snprintf(nm, sizeof(nm), "%.44s", (slabel && slabel[0]) ? slabel : "?");
		nm[sizeof(nm) - 1] = '\0';
		dbglog("[NativeMenu] section name=%s sw=%d on=%d desc=%d groups=%d",
			nm, NativeBridge_SectionSw(secIdx), swOn, hasDesc ? 1 : 0, groups);
	}
	// A11 (ch 82) bounded first-open receipt: one line per section per
	// session (no per-frame/per-row log). rowOffset 0 = section's first page.
	// A17 (ch 88 step 7): wave=1 field for the ten wave-1 sections; pages
	// computed from the real builder entry count (desc + group headers +
	// rows, including the More/Back split). A registry fault (rowCount < 0)
	// does not burn the one-shot slot.
	if(offset == 0 && rowCount >= 0 && secIdx >= 0 &&
	   secIdx < (int)(sizeof(s_sectionChecked) / sizeof(s_sectionChecked[0])) &&
	   !s_sectionChecked[secIdx]){
		s_sectionChecked[secIdx] = true;
		int pages = CountSectionPages(totalEntries);
		int wave = SectionWaveForIndex(secIdx);
		if(wave > 0){
			dbglog("[NativeMenu] section check wave=%d id=%s rows=%d pages=%d",
				wave, (sid && sid[0]) ? sid : "?", total, pages);
		}else{
			dbglog("[NativeMenu] section check id=%s rows=%d pages=%d",
				(sid && sid[0]) ? sid : "?", total, pages);
		}
	}
	int remaining = totalEntries - offset;
	bool needMore = remaining > 11;
	int maxRows = needMore ? 10 : 11;
	int entryIdx = 0, added = 0;
	if(hasDesc){
		if(entryIdx >= offset && added < maxRows){
			char* dst = PrepareOwnedLabel(needMore ? 2 : 1);
			if(dst)
				BuildSectionDescText(dst, 96, sdesc, secOff ? 1 : 0);
			AddItem(IK_DESC, dst ? dst : "?", (short)secIdx, -1, -1, NULL);
			added++;
		}
		entryIdx++;
	}
	const char* prevGrp = "";
	for(int i = 0; i < rowCount && added < maxRows; i++){
		void* row = NativeBridge_RowAt(i);
		if(!row || !RowTabMatches(row, sid)) continue;
		const char* key = NULL;
		__try { key = NativeBridge_RowKey(row); } __except(EXCEPTION_EXECUTE_HANDLER) { key = NULL; }
		if(NativeMenu_RowHiddenBySkinKey(key)) continue;
		const char* g = RowGroupOf(row);
		const bool hasG = (g && g[0]);
		if(hasG){
			if(!SameRowGroup(g, prevGrp)){
				prevGrp = g;
				if(entryIdx >= offset && added < maxRows){
					char* dst = PrepareOwnedLabel(needMore ? 2 : 1);
					if(dst) CopyTrimmedEllipsis(dst, 96, g, 60);
					AddItem(IK_GROUP, dst ? dst : g, (short)secIdx, -1, -1, NULL);
					added++;
				}
				entryIdx++;
				if(added >= maxRows) break;
			}
		} else {
			prevGrp = "";
		}
		if(entryIdx >= offset && added < maxRows){
			const char* label = NativeBridge_RowLabel(row);
			// key already resolved above (visibility gate)
			// A18 (ch 43 gap): the Film grain section carries two registry rows
			// both labelled "Grain filter" (grainEnable FX pass + grainFilter
			// legacy kernel). Disambiguate in the native label only; the ImGui
			// registry label stays untouched.
			if(key && strncmp(key, "grainEnable", 16) == 0)
				label = "Grain FX pass";
			AddItem(IK_SETTING, (label && label[0]) ? label : (key ? key : "?"), (short)secIdx, (short)i, -1, key);
			added++;
		}
		entryIdx++;
	}
	if(offset + added < totalEntries)
		AddItem(IK_MORE, "More >", (short)secIdx, (short)(offset + added), -1, NULL);
	if(total == 0)
		AddItem(IK_OPEN_OVERLAY, "Advanced editor"); // zero-row section: overlay action, not a dead page
	AddItem(IK_BACK, "Back");
}

// ---- value formatting + edits --------------------------------------------
// Presentation (ON/OFF, enum name-only, " [RO]") is owned by the shared core
// (MenuCore_FormatNative, reached through NativeBridge_RowFormatNative). The
// bridge appends " [RO]" for read-only rows; it returns 1 so DrawPage can dim
// the value. Stale-row "?" lives in NativeMenu_DrawPage; SEH fallback "?" is
// kept here exactly as before.
static void FormatRowValue(void* row, char* out, int outSize, bool* outReadOnly)
{
	if(outReadOnly) *outReadOnly = false;
	if(!out || outSize <= 0) return;
	out[0] = '\0';
	if(!row) return;
	__try {
		if(NativeBridge_RowFormatNative(row, out, outSize) != 0){
			if(outReadOnly) *outReadOnly = true;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		strncpy(out, "?", (size_t)outSize - 1);
	}
	out[outSize - 1] = '\0';
}

static void PersistConfigAndExtras(void)
{
	char p[MAX_PATH];
	p[0] = '\0';
	IniPathForSlot(currentConfig, p, (int)sizeof(p));
	if(p[0] == '\0') return;
	saveConfigTo(p);
	NativeBridge_MenuWriteMissingIniKeys(p);
}

// Hard runtime override probe (A9, parity gap 7): colorFilter under PBR is
// forced to Modern every frame. Used both as the input guard and as the
// re-check immediately before a write (defence in depth).
static bool IsRowHardOverridden(void* row)
{
	if(!row) return false;
	char eff[64];
	eff[0] = '\0';
	char why[160];
	why[0] = '\0';
	int hard = 0;
	__try {
		hard = NativeBridge_RowHardOverride(row, eff, (int)sizeof(eff), why, (int)sizeof(why));
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		hard = 0;
	}
	return hard != 0;
}

// Overflow-safe float -> int for lo/hi bounds (NaN + out-of-range guards).
static int SafeF2I(float f)
{
	if(!(f == f)) return 0; // NaN
	if(f > 2147483520.0f) return 2147483520;
	if(f < -2147483520.0f) return -2147483520;
	return (int)f;
}

// A14 (ch 85): mult is the repeat-acceleration multiplier (1 or x4), applied
// to INT/FLOAT step edits ONLY; all other kinds ignore it. Returns the
// effective step magnitude applied (0 when nothing was written).
static float ApplySettingEdit(void* row, int dir, int mult, int* outChanged = NULL)
{
	if(outChanged) *outChanged = 0;
	if(!row || dir == 0) return 0.0f;
	if(IsRowHardOverridden(row)) return 0.0f; // never write a hard-overridden row
	if(mult < 1) mult = 1;
	if(mult > kRepeatFastMult) mult = kRepeatFastMult;
	int kind = NativeBridge_RowEditKind(row);
	bool changed = false;
	const char* editKind = NULL; // A10 receipt tag: mask | noise | enum
	float appliedStep = 0.0f;

	switch(kind){
	case MERK_BOOL:
	case MERK_BOOL8:
	case MERK_MASK: {
		int v = 0;
		if(!NativeBridge_RowGetInt(row, &v)) return 0.0f;
		NativeBridge_RowSetInt(row, v ? 0 : 1);
		if(kind == MERK_MASK) editKind = "mask";
		changed = true;
		break;
	}
	case MERK_ENUM: {
		// A10 (ch 81 steps 1+6): sync the PresetChoice BEFORE stepping so
		// the combo is honest and the onEdit snapshot/init state exists.
		NativeBridge_RowSyncChoice(row);
		int v = 0;
		if(!NativeBridge_RowGetInt(row, &v)) return 0.0f;
		int count = NativeBridge_RowEnumCount(row);
		if(count <= 0) return 0.0f;
		int base = NativeBridge_RowBase(row);
		int idx = (v - base) + (dir > 0 ? 1 : -1);
		if(idx < 0) idx = count - 1;
		if(idx >= count) idx = 0;
		NativeBridge_RowSetInt(row, base + idx);
		editKind = "enum";
		changed = true;
		break;
	}
	case MERK_INT: {
		int v = 0;
		if(!NativeBridge_RowGetInt(row, &v)) return 0.0f;
		const char* ekey = NativeBridge_RowKey(row);
		// A13 (ch 84 step 5): keySwitch/keyReload step 1 (scan-code precision
		// lives in the overlay precise editor; native never captures keys).
		int step = (ekey && MenuCore_RowIsHexKey(ekey)) ? 1
			: (int)MenuCore_StepFor(MERK_INT, ekey,
				NativeBridge_RowLo(row), NativeBridge_RowHi(row));
		if(step <= 0) step = 1;
		// A14: accelerated step (64-bit product, bounded before cast).
		long long scaled = (long long)step * (long long)mult;
		if(scaled > 0x40000000LL) scaled = 0x40000000LL;
		int total = (int)scaled;
		if(total <= 0) total = 1;
		int lo = SafeF2I(NativeBridge_RowLo(row));
		int hi = SafeF2I(NativeBridge_RowHi(row));
		if(lo > hi){ int t = lo; lo = hi; hi = t; }
		long long want = (long long)v + (dir > 0 ? (long long)total : -(long long)total);
		if(want < (long long)lo) want = (long long)lo;
		if(want > (long long)hi) want = (long long)hi;
		NativeBridge_RowSetInt(row, (int)want);
		appliedStep = (float)total;
		changed = true;
		break;
	}
	case MERK_FLOAT: {
		float v = 0.0f;
		if(!NativeBridge_RowGetFloat(row, &v)) return 0.0f;
		if(!(v == v)) return 0.0f; // NaN guard
		float step = MenuCore_StepFor(MERK_FLOAT, NativeBridge_RowKey(row),
			NativeBridge_RowLo(row), NativeBridge_RowHi(row));
		if(!(step > 1e-7f) || step > 1e9f) step = 0.01f;
		float fstep = step;
		if(mult > 1){
			float scaled = step * (float)mult;
			if(scaled > 1e-7f && scaled < 1e9f) fstep = scaled;
		}
		float nv = v + (dir > 0 ? fstep : -fstep);
		if(!(nv == nv)) return 0.0f; // NaN guard
		float lo = NativeBridge_RowLo(row);
		float hi = NativeBridge_RowHi(row);
		if(!(lo == lo)) lo = -1e30f;
		if(!(hi == hi)) hi = 1e30f;
		if(lo > hi){ float t = lo; lo = hi; hi = t; }
		if(nv < lo) nv = lo;
		if(nv > hi) nv = hi;
		float q = floorf(nv / step + 0.5f) * step;
		if(!(q == q)) q = nv; // NaN guard
		if(q < lo) q = lo;
		if(q > hi) q = hi;
		NativeBridge_RowSetFloat(row, q);
		appliedStep = fstep;
		changed = true;
		break;
	}
	case MERK_NOISEQ: {
		// A10 (ch 81 step 4): cycle 0..3 through the menu accessors; q >= 3
		// all show as the 1024 px tile (shown index 3), so step from there
		// and never write an out-of-range index back.
		int cur = NativeBridge_MenuGetNoiseQuality();
		int shown = (cur >= 0 && cur <= 3) ? cur : (cur > 3 ? 3 : 0);
		int nv = shown + (dir > 0 ? 1 : -1);
		if(nv < 0) nv = 3;
		if(nv > 3) nv = 0;
		NativeBridge_MenuSetNoiseQuality(nv);
		editKind = "noise";
		changed = true;
		break;
	}
	default:
		return 0.0f;
	}

	if(!changed) return 0.0f;
	if(outChanged) *outChanged = 1;

	// A18 (ch 42 hardening): run the menu-side range guards (tonemap min/max
	// pin, curve bounds, SSAO/env/chrome clamps) BEFORE FinishRowEdit and
	// persist, so the INI never holds tonemapMinExposure > tonemapMaxExposure.
	__try { NativeBridge_ClampMenuRanges(); } __except(EXCEPTION_EXECUTE_HANDLER) {}

	__try {
		NativeBridge_FinishRowEdit(row, 1);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		__try { resetValues(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}

	// A10: the bridge re-syncs the four PresetChoice combos inside
	// FinishRowEdit (mask/field edits flip their combo to Custom via onEdit).

	__try { PersistConfigAndExtras(); } __except(EXCEPTION_EXECUTE_HANDLER) {}

	if(dbglog_throttle("NativeMenu.set")){
		char valBuf[96];
		valBuf[0] = '\0';
		FormatRowValue(row, valBuf, (int)sizeof(valBuf), NULL);
		dbglog("[NativeMenu] set key=%s value=%s",
			NativeBridge_RowKey(row) ? NativeBridge_RowKey(row) : "?", valBuf);
	}

	// A10 (ch 81 step 7): `[NativeMenu] edit key=... kind=mask|noise|enum
	// shim=...`, change-only and throttled (dbglog_throttle 2 s), bounded
	// buffers, no per-frame logging.
	if(editKind && dbglog_throttle("NativeMenu.edit")){
		char keyBuf[48];
		keyBuf[0] = '\0';
		const char* k = NativeBridge_RowKey(row);
		snprintf(keyBuf, sizeof(keyBuf), "%s", (k && k[0]) ? k : "?");
		keyBuf[sizeof(keyBuf) - 1] = '\0';
		char shimBuf[48];
		shimBuf[0] = '\0';
		NativeBridge_RowEditShimName(row, shimBuf, (int)sizeof(shimBuf));
		dbglog("[NativeMenu] edit key=%s kind=%s shim=%s",
			keyBuf, editKind, shimBuf[0] ? shimBuf : "none");
	}
	return appliedStep;
}

// A14 (ch 85 step 8 / ch 93): bounded receipt on repeat engage (row change)
// and first acceleration only; callers guard with dbglog_throttle.
static void LogInputRepeatReceipt(float step, int rep)
{
	char kb[48];
	kb[0] = '\0';
	if(g_repeatRowKey[0]){
		snprintf(kb, sizeof(kb), "%.44s", g_repeatRowKey);
		kb[sizeof(kb) - 1] = '\0';
	}
	dbglog("[NativeMenu] input repeat key=%s step=%g rep=%d",
		kb[0] ? kb : "?", step, rep);
}

// ---- A16 (ch 87 step 4): CFont base state snapshot / restore ------------
// Bounded raw byte copy of the CFont globals touched by our style setters
// (SetScale/SetColor/SetFontStyle/SetEdge/SetOrientation/SetBackground/
// SetProportional/SetWrapx/SetCentreSize/SetRightJustifyWrap/SetDropColor).
// Stack snapshot, no heap, SEH-fenced; restore on every exit path.
static bool CFontStateSave(unsigned char* out)
{
	if(!out) return false;
	__try {
		if(!SafeReadableSpan(kCFontStateAddr, kCFontStateSize)) return false;
		memcpy(out, (const void*)kCFontStateAddr, kCFontStateSize);
		return true;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

static void CFontStateRestore(const unsigned char* in)
{
	if(!in) return;
	__try {
		if(SafeReadableSpan(kCFontStateAddr, kCFontStateSize))
			memcpy((void*)kCFontStateAddr, in, kCFontStateSize);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// ---- vanilla-convention drawing ------------------------------------------
static void MenuBaseFontSetup(void)
{
	// DrawStandardMenus prologue (exe 0x5794AA-0x579501).
	g_fontSetBackground(false, false);
	g_fontSetProportional(true);
	g_fontSetOrientation(kFontLeft);
	int w = 640;
	if(RsGlobal && RsGlobal->MaximumWidth > 0)
		w = (int)RsGlobal->MaximumWidth;
	g_fontSetWrapx((float)(w - 10));
	g_fontSetRightWrap(10.0f);
	g_fontSetCentreSize((float)w);
}

// ---- P2 (V4): shell chrome — eyebrow, text-only bundle mark, Pricedown
// page title, read-only 3-segment breadcrumb strip + 2 px sunset underline ---
// Style Spec v1 §2/§3: brand eyebrow (40,14) FONT_MENU 0.36/0.55 secondary;
// bundle mark "VI" (FONT_PRICEDOWN 0.70/1.10 vi-pink, edge 1 + vi-night drop)
// right X=604 Y=18 with tiny "LAUNCH SERIES" (FONT_MENU 0.30/0.45) beneath;
// page title (FONT_PRICEDOWN 0.95/1.65 vi-text-title, edge 1 + drop) at
// (40,26) max 480 px; breadcrumb (FONT_MENU 0.42/0.62; active cream, inactive
// secondary, "/" muted) at (40,62) with a 2 px sunset underline at Y=74
// (flamingo / coral / tangerine, coral centre). All drawn strings are static
// literals or bounded stack copies; '+' -> " PLUS" so the hook glyph never
// renders; no heap/statics mutated, no Config/INI writes, no clock writes.
static const char* const kStyleEyebrowText   = "GRAND THEFT AUTO \xB7 SAN ANDREAS REMASTERED";
static const char* const kStyleBundleMark    = "VI";
static const char* const kStyleBundleSubText = "LAUNCH SERIES";
static const char* const kStyleCrumbSepText  = "/";

// V9 (D1): the shared dbglog_first 64-slot hash table is fully occupied by
// literal keys across the compiled src/** tree (163 unique keys over 64 slots,
// 0 empty slots), so renaming a key alone cannot make a new receipt
// collision-free. Old menu keys collided: markers slot 5 with
// neodrops_device_recreate, motion slot 59 with RaceHooksInstalled/
// RaceCpUpdateFault/RaceStartSkipNoData, measure slot 27 with
// RaceHooksDisabled. These three receipts therefore use a menu-local POD
// one-shot table (same approach as the buildingPipe/bld_variants file-local
// receipts): bounded, static, zero heap, never per frame, and immune to other
// modules' dbglog_first keys. Reference labels for the receipts:
//   markers NativeMenu.style_state_markers_v9
//   motion  NativeMenu.style_motion_clocks_v9
//   measure NativeMenu.style_measure_fail_once_v9
enum StyleReceiptId {
	SR_MEASURE_FALLBACK = 0,
	SR_MARKERS,
	SR_MOTION,
	SR_SIMPLIFIED,
	SR_POLISH,
	SR_COUNT
};
static bool s_styleReceiptFired[SR_COUNT]; // zero-init POD; one-shot per process
static bool StyleReceiptFirst(StyleReceiptId id)
{
	const int i = (int)id;
	if(i < 0 || i >= (int)SR_COUNT) return false;
	if(s_styleReceiptFired[i]) return false;
	s_styleReceiptFired[i] = true;
	return true;
}

// Failure-only, one-shot per session: style fallback receipt (bounded, never
// per frame). V9: local one-shot guard (was dbglog_first key
// NativeMenu.style_measure_fail_once, slot 27 collided with RaceHooksDisabled).
static void Style_ReportFallback(const char* reason)
{
	if(!reason || !reason[0]) return;
	if(StyleReceiptFirst(SR_MEASURE_FALLBACK))
		dbglog("[NativeMenu] style fallback reason=%s", reason);
}

// Bounded drawn-copy builder: copies src into dst (dstSize bytes, always NUL),
// replaces the hook-glyph '+' with " PLUS" (no '+' in drawn copy) and
// optionally uppercases ASCII at the format boundary.
static void Style_ShellCopy(char* dst, int dstSize, const char* src, bool upper)
{
	if(!dst || dstSize <= 0) return;
	dst[0] = '\0';
	if(!src || !src[0]) return;
	int o = 0;
	for(int i = 0; src[i] && o < dstSize - 1; i++){
		char c = src[i];
		if(c == '+'){
			const char* add = upper ? " PLUS" : " plus";
			for(int k = 0; add[k] && o < dstSize - 1; k++) dst[o++] = add[k];
			continue;
		}
		if(upper && c >= 'a' && c <= 'z') c = (char)(c - ('a' - 'A'));
		dst[o++] = c;
	}
	dst[o] = '\0';
}

// Page title at the format boundary: root -> GRAPHICS, other pages -> page
// label only (legacy "Graphics > " / "Graphics - " prefix stripped per plan
// §2.1 page-title row); ASCII uppercase for the Pricedown atlas, '+' -> PLUS.
static void Style_TitleCopy(char* dst, int dstSize, const char* title)
{
	if(!dst || dstSize <= 0) return;
	dst[0] = '\0';
	const char* src = (title && title[0]) ? title : kRootTitle;
	int rlen = Style_TextLenBounded(kRootTitle, 32);
	if(rlen > 0 && strncmp(src, kRootTitle, (size_t)rlen) == 0){
		const char* rest = src + rlen;
		if(rest[0] == ' ' && (rest[1] == '>' || rest[1] == '-')){
			rest += 2;
			while(*rest == ' ') rest++;
			if(*rest) src = rest;
		}
	}
	Style_ShellCopy(dst, dstSize, src, true);
}

// Breadcrumb segment name for a page state (neutral UI names only; no mod
// name, no '+' glyph: "Diag Forward+" is never emitted).
static const char* Style_CrumbSegForState(const PageState* ps)
{
	if(!ps) return NULL;
	if(ps->type == PT_ROOT) return kRootTitle;
	if(ps->type == PT_CATEGORY){
		int cat = (int)ps->cat;
		int catCount = MenuNav_CategoryCount();
		if(catCount <= 0) catCount = 1;
		if(cat < 0 || cat >= catCount) cat = 0;
		return MenuNav_CategoryName(cat);
	}
	if(ps->type == PT_SECTION){
		int sec = ps->section;
		int sc = NativeBridge_SectionCount();
		if(sc > 0 && (sec < 0 || sec >= sc)) sec = 0;
		return NativeBridge_SectionLabel(sec);
	}
	if(ps->type == PT_PRESETS) return "Presets";
	if(ps->type == PT_CHANGED) return "Modified";
	if(ps->type == PT_NAMED) return "Custom configs";
	return NULL;
}

// Fill up to maxSegs (<= kStyleCrumbMaxSegs) breadcrumb segments from the page
// stack, collapsing More-page duplicates exactly like BuildCrumbs. Stacks
// deeper than maxSegs collapse earlier segments into "..." and keep the last
// (maxSegs - 1) (research: truncate earlier segments, never wrap). Segment 0
// is the root; the last segment is the active page. Always NUL-terminated,
// stack only, no heap.
static int Style_BuildCrumbSegs(char (*segs)[48], int maxSegs)
{
	if(!segs || maxSegs <= 0) return 0;
	if(maxSegs > kStyleCrumbMaxSegs) maxSegs = kStyleCrumbMaxSegs;
	const char* names[16];
	int n = 0;
	PageState prev;
	memset(&prev, 0, sizeof(prev));
	bool havePrev = false;
	for(int i = 0; i < g_pageStackTop && i < 16; i++){
		const PageState& ps = g_pageStack[i];
		if(havePrev && ps.type == prev.type && ps.cat == prev.cat && ps.section == prev.section)
			continue; // duplicate pushed by a More page
		const char* seg = Style_CrumbSegForState(&ps);
		if(!seg || !seg[0]) seg = "?";
		if(n < 16) names[n++] = seg;
		prev = ps;
		havePrev = true;
	}
	if(n <= 0){
		names[0] = kRootTitle;
		n = 1;
	}
	int outN = 0;
	if(n > maxSegs){
		segs[outN][0] = '.'; segs[outN][1] = '.'; segs[outN][2] = '.'; segs[outN][3] = '\0';
		outN++;
		for(int i = n - (maxSegs - 1); i < n && outN < maxSegs; i++){
			Style_ShellCopy(segs[outN], 48, names[i], true);
			outN++;
		}
	}else{
		for(int i = 0; i < n && outN < maxSegs; i++){
			Style_ShellCopy(segs[outN], 48, names[i], true);
			outN++;
		}
	}
	return outN;
}

// Read-only breadcrumb strip at (40,62): up to 3 segments, active = last
// (vi-text-title) with a 2 px 3-segment sunset underline at Y=74, inactive
// vi-text-secondary, "/" separator muted; all rects drawn before the text.
// Measured truncation inside the 40..604 strip; overflow hides earlier
// segments rather than overlapping or wrapping.
static void Style_DrawCrumbStrip(void* self, float slideY = 0.0f, float alphaT = 1.0f)
{
	if(!self) return;
	if(!(slideY == slideY)) slideY = 0.0f;
	char segs[kStyleCrumbMaxSegs][48];
	for(int i = 0; i < kStyleCrumbMaxSegs; i++) segs[i][0] = '\0';
	int n = Style_BuildCrumbSegs(segs, kStyleCrumbMaxSegs);
	if(n <= 0) return;
	if(n > kStyleCrumbMaxSegs) n = kStyleCrumbMaxSegs;

	const StyleTypeToken& ct = Style_TypeToken(ST_CRUMB);
	const float leftPx = g_stretchX(self, kStyleCrumbX);
	const float rightPx = g_stretchX(self, kStyleCrumbRightX);
	const float textY = g_stretchY(self, kStyleCrumbY + slideY);
	const float sepPad = Style_StretchSpanX(self, kStyleCrumbSepPad);
	float avail = rightPx - leftPx;
	if(!(avail > 0.0f)) return;

	// CFont state for measurement (crumb face/scale/edge/drop, inactive colour).
	const UiPalette& pal = UiSkin_Pal();
	Style_ApplyType(self, ST_CRUMB, Style_ScaleAlpha(pal.textSecondary, alphaT));
	float sepW = Style_MeasureText(kStyleCrumbSepText, 4, ct.scaleX) + 2.0f * sepPad;
	float w[kStyleCrumbMaxSegs];
	float maxW[kStyleCrumbMaxSegs];
	float sum = 0.0f;
	for(int i = 0; i < n; i++){
		w[i] = Style_MeasureText(segs[i], 48, ct.scaleX);
		if(!(w[i] > 0.0f)) w[i] = 0.0f;
		maxW[i] = w[i];
		sum += w[i];
	}
	for(int i = 1; i < n; i++) sum += sepW;

	if(sum > avail){
		if(n == 1){
			maxW[0] = avail;
		}else{
			float ellW = Style_MeasureText("...", 4, ct.scaleX);
			float inactiveBudget = avail - sepW * (float)(n - 1);
			if(inactiveBudget < 0.0f) inactiveBudget = 0.0f;
			float activeW = w[n - 1];
			if(activeW > inactiveBudget) activeW = inactiveBudget;
			float each = (inactiveBudget - activeW) / (float)(n - 1);
			if(each < ellW){
				// No room for earlier segments: hide them, show the active one.
				char tmp[48];
				memcpy(tmp, segs[n - 1], sizeof(tmp));
				tmp[sizeof(tmp) - 1] = '\0';
				memcpy(segs[0], tmp, sizeof(tmp));
				n = 1;
				maxW[0] = avail;
			}else{
				for(int i = 0; i < n - 1; i++) maxW[i] = each;
				maxW[n - 1] = activeW;
			}
		}
	}

	char disp[kStyleCrumbMaxSegs][64];
	float x[kStyleCrumbMaxSegs];
	float dw[kStyleCrumbMaxSegs];
	for(int i = 0; i < kStyleCrumbMaxSegs; i++){
		disp[i][0] = '\0';
		x[i] = 0.0f;
		dw[i] = 0.0f;
	}
	float cur = leftPx;
	for(int i = 0; i < n; i++){
		if(maxW[i] > 0.0f)
			Style_TruncateToWidth(segs[i], disp[i], (int)sizeof(disp[i]), maxW[i], ct.scaleX);
		if(!disp[i][0] && segs[i][0]){
			// Truncation/measure failure: skip this segment text (never
			// overflow the strip) and flag the bounded fallback receipt.
			Style_ReportFallback("measure");
		}
		dw[i] = disp[i][0] ? Style_MeasureText(disp[i], 64, ct.scaleX) : 0.0f;
		if(!(dw[i] > 0.0f)) dw[i] = 0.0f;
		x[i] = cur;
		cur += dw[i];
		if(i < n - 1) cur += sepW;
	}

	// Rects first: 2 px active-segment underline at Y=74 (3 sunset segments,
	// flamingo / coral / tangerine with coral in the centre per spec).
	int act = n - 1;
	if(disp[act][0] && dw[act] > 0.0f){
		float ux0 = x[act];
		float ux1 = x[act] + dw[act];
		float uy0 = g_stretchY(self, (float)kStyleCrumbUnderlineY + slideY);
		float uy1 = g_stretchY(self, (float)(kStyleCrumbUnderlineY + kStyleCrumbUnderlineH) + slideY);
		float uh = uy1 - uy0;
		if(uh < 1.0f) uh = 1.0f;
		float uw = (ux1 - ux0) / (float)kStyleCrumbUnderlineSegs;
		for(int s = 0; s < kStyleCrumbUnderlineSegs; s++){
			float sx0 = ux0 + uw * (float)s;
			float sx1 = (s == kStyleCrumbUnderlineSegs - 1) ? ux1 : ux0 + uw * (float)(s + 1);
			if(sx1 > sx0)
				Style_DrawRect(sx0, uy0, sx1 - sx0, uh,
					Style_ScaleAlpha(pal.underline[s], alphaT));
		}
	}

	// Text: inactive segments secondary, active segment cream, absent segments
	// (empty after truncation) skipped; separators muted between drawn segments.
	for(int i = 0; i < n; i++){
		if(disp[i][0]){
			bool isActive = (i == n - 1);
			Style_ApplyType(self, ST_CRUMB, Style_ScaleAlpha(isActive ? pal.textTitle : pal.textSecondary, alphaT));
			g_fontSetOrientation(kFontLeft);
			g_fontPrintString(x[i], textY, disp[i]);
		}
		if(i < n - 1 && disp[i][0] && disp[i + 1][0]){
			float sx = x[i] + dw[i] + sepPad;
			if(sx + sepW <= rightPx + 1.0f){
				Style_ApplyType(self, ST_CRUMB, Style_ScaleAlpha(pal.textDisabled, alphaT));
				g_fontSetOrientation(kFontLeft);
				g_fontPrintString(sx, textY, kStyleCrumbSepText);
			}
		}
	}
}

// Brand eyebrow + text-only bundle mark. Eyebrow FONT_MENU 0.36/0.55
// secondary at (40,14), capped before the bundle mark's measured left edge.
// Bundle mark "VI" FONT_PRICEDOWN 0.70/1.10 vi-pink (edge 1 + vi-night drop)
// right-aligned at X=604 Y=18, tiny "LAUNCH SERIES" FONT_MENU 0.30/0.45
// secondary beneath at Y=38 (open decision #1: text-only, no logo bitmap).
static void Style_DrawEyebrowAndBundle(void* self, float slideY = 0.0f, float alphaT = 1.0f)
{
	if(!self) return;
	if(!(slideY == slideY)) slideY = 0.0f;
	const float leftX = g_stretchX(self, kStyleEyebrowX);
	const float rightX = g_stretchX(self, kStyleBundleRightX);
	const float gapPx = Style_StretchSpanX(self, kStyleEyebrowGap);
	const float eyebrowY = g_stretchY(self, kStyleEyebrowY + slideY);
	const float bundleY = g_stretchY(self, kStyleBundleY + slideY);
	const float bundleSubY = g_stretchY(self, kStyleBundleSubY + slideY);

	// Measure the bundle mark + sub-label (under their own CFont type tokens)
	// so the eyebrow ends before the bundle mark with a 16 px gap.
	const StyleTypeToken& bt = Style_TypeToken(ST_BUNDLE);
	const StyleTypeToken& st = Style_TypeToken(ST_BUNDLE_SUB);
	const StyleTypeToken& et = Style_TypeToken(ST_EYEBROW);
	const UiPalette& pal = UiSkin_Pal();
	RGBA pinkC = Style_ScaleAlpha(pal.pink, alphaT);
	RGBA secC = Style_ScaleAlpha(pal.textSecondary, alphaT);
	Style_ApplyType(self, ST_BUNDLE, pinkC);
	float bundleW = Style_MeasureText(kStyleBundleMark, 8, bt.scaleX);
	Style_ApplyType(self, ST_BUNDLE_SUB, secC);
	float bundleSubW = Style_MeasureText(kStyleBundleSubText, 24, st.scaleX);
	float bundleWMax = bundleW;
	if(bundleSubW > bundleWMax) bundleWMax = bundleSubW;
	if(!(bundleWMax > 0.0f)) bundleWMax = 0.0f;

	// Eyebrow: measured truncation inside [40 .. bundle left - 16], capped at
	// the 480 px title budget band so it never reaches the bundle mark.
	float eyebrowMaxW = rightX - bundleWMax - gapPx - leftX;
	float budgetCap = Style_StretchSpanX(self, (float)kStyleTitleMaxW);
	if(eyebrowMaxW > budgetCap) eyebrowMaxW = budgetCap;
	if(eyebrowMaxW > 0.0f){
		char eDisp[64];
		eDisp[0] = '\0';
		Style_ApplyType(self, ST_EYEBROW, secC);
		Style_TruncateToWidth(kStyleEyebrowText, eDisp, (int)sizeof(eDisp), eyebrowMaxW, et.scaleX);
		if(!eDisp[0]) Style_ReportFallback("measure");
		if(eDisp[0]){
			g_fontSetOrientation(kFontLeft);
			Style_ApplyType(self, ST_EYEBROW, secC);
			g_fontPrintString(leftX, eyebrowY, eDisp);
		}
	}

	// Bundle mark (text-only): static literals, right-aligned at X=604.
	Style_ApplyType(self, ST_BUNDLE, pinkC);
	g_fontSetOrientation(kFontRight);
	g_fontPrintString(rightX, bundleY, kStyleBundleMark);
	Style_ApplyType(self, ST_BUNDLE_SUB, secC);
	g_fontSetOrientation(kFontRight);
	g_fontPrintString(rightX, bundleSubY, kStyleBundleSubText);
}

// Page title: FONT_PRICEDOWN 0.95/1.65 vi-text-title (edge 1 + vi-night drop)
// at (40,26), one line, max 480 px, measured truncation with "..." tail.
static void DrawMenuTitle(void* self, const char* title, float slideY = 0.0f, float alphaT = 1.0f)
{
	if(!self) return;
	if(!UiSkin_IsV()){
		// SA-classic: pre-V1 plain title (GOTHIC, SA light blue), no VI chrome.
		const UiPalette& palSA = UiSkin_Pal();
		const char* t = (title && title[0]) ? title : kRootTitle;
		g_fontSetOrientation(kFontLeft);
		g_fontSetStyle(kFontGothic);
		g_fontSetScale(g_stretchX(self, kTitleScaleX), g_stretchY(self, kTitleScaleY));
		g_fontSetEdge(1);
		g_fontSetColor(palSA.textTitle);
		g_fontSetDropColor(palSA.dropColor);
		g_fontPrintString(g_stretchX(self, kTitleX), g_stretchY(self, kTitleY), t);
		return;
	}
	const StyleTypeToken& tt = Style_TypeToken(ST_TITLE);
	float maxPx = Style_StretchSpanX(self, (float)kStyleTitleMaxW);
	if(!(maxPx > 0.0f)) return;
	char up[64];
	Style_TitleCopy(up, (int)sizeof(up), title);
	if(!up[0]) Style_ShellCopy(up, (int)sizeof(up), kRootTitle, true);
	if(!up[0]) return;

	if(!(slideY == slideY)) slideY = 0.0f;
	RGBA titleCol = Style_ScaleAlpha(UiSkin_Pal().textTitle, alphaT);
	Style_ApplyType(self, ST_TITLE, titleCol);
	char disp[64];
	disp[0] = '\0';
	Style_TruncateToWidth(up, disp, (int)sizeof(disp), maxPx, tt.scaleX);
	if(!disp[0]){
		// Truncation/measure failure: bounded hard copy (never wider than the cap).
		Style_ReportFallback("measure");
		int k = Style_TextLenBounded(up, 16);
		if(k > (int)sizeof(disp) - 1) k = (int)sizeof(disp) - 1;
		if(k < 0) k = 0;
		memcpy(disp, up, (size_t)k);
		disp[k] = '\0';
	}
	if(!disp[0]) return;
	g_fontSetOrientation(kFontLeft);
	Style_ApplyType(self, ST_TITLE, titleCol);
	g_fontPrintString(g_stretchX(self, kStyleTitleX), g_stretchY(self, kStyleTitleY + slideY), disp);
}

// Shell chrome order: eyebrow + bundle (top), page title, crumb strip. All
// inside the 24 px side / 12 px top safe margins; ends at Y=76 before the row
// grid at Y=100 (bar top 97).
static void Style_DrawShellChrome(void* self, const char* title, float slideY = 0.0f, float alphaT = 1.0f)
{
	if(!self) return;
	if(!UiSkin_IsV()){
		// SA-classic: pre-V1 plain title only (no VI eyebrow/bundle/crumbs/underline).
		DrawMenuTitle(self, title);
		return;
	}
	if(!(slideY == slideY)) slideY = 0.0f;
	Style_DrawEyebrowAndBundle(self, slideY, alphaT);
	DrawMenuTitle(self, title, slideY, alphaT);
	Style_DrawCrumbStrip(self, slideY, alphaT);
}

static void DrawSelectionArrow(void* self, float scaledX, float scaledY, unsigned char itemAlign, const char* label)
{
	if(!self || !label || !label[0]) return;
	if(!MapLoadedOf(self)) return;
	unsigned char screen = CurrentScreenOf(self);
	if(screen == kScreenMap || screen == kScreenBrief) return;
	if(screen == 13 || screen == 14 || screen == 18) return;
	void* sprite = (void*)((DWORD)self + kOffFrontEndSprites);
	if(!SafeReadableSpan((DWORD)sprite, sizeof(void*))) return;
	if(*(void**)sprite == NULL) return;

	float pad = g_stretchX(self, kArrowLeftPad);
	float xOff;
	if(itemAlign == kAlignRight){
		xOff = scaledX + pad;
	} else if(itemAlign == kAlignLeft){
		xOff = scaledX - pad;
	} else {
		float width = 0.0f;
		__try { width = g_fontGetStringWidth(label, 1, 0); } __except(EXCEPTION_EXECUTE_HANDLER) { width = 0.0f; }
		xOff = scaledX - pad - width * 0.5f;
	}
	int xOffInt = (int)xOff; // vanilla truncates xOffset with __ftol (0x57A503)
	float sx5  = g_stretchX(self, kArrowDown);
	float sx32 = g_stretchX(self, kArrowWidth);
	float sx47 = g_stretchX(self, kArrowUp);
	// CRect memory layout: left, top, right, bottom (vanilla ctor args left,bottom,right,top).
	float rect[4];
	rect[0] = (float)xOffInt;
	rect[1] = scaledY + sx47;
	rect[2] = (float)xOffInt + sx32;
	rect[3] = scaledY - sx5;
	RGBA white = kColWhite;
	__try { g_spriteDraw(sprite, rect, &white); } __except(EXCEPTION_EXECUTE_HANDLER) {}
}

// Row draw kinds for the Style Spec v1 typography table.
enum RowDrawKind : unsigned char {
	RDK_ROW = 0,    // normal/selected/disabled setting or action row (FONT_MENU 0.70/1.00)
	RDK_GROUP,      // group header (FONT_MENU 0.52/0.80, uppercase, secondary)
	RDK_DESC,       // section description (FONT_SUBTITLES 0.46/0.85, secondary)
	RDK_MESSAGE     // disabled informational row (row scale, vi-text-disabled)
};

// One row draw path for page rows and the ADVANCED entry row. P1 (V2):
// Style Spec v1 row/value typography + palette (selected vi-text-title,
// normal vi-text-body, group/desc secondary, message/disabled value
// vi-text-disabled), measured truncation (label ends before X=520 and
// before the right value column; value capped at 600 - max width), group
// header hairline, and the native arrow only where showArrow is passed
// (screen-27 entry row). The wide selection bar + rail is drawn beforehand
// by Style_DrawSelectionBar (rects before text).
// V5 (Style Spec v1): trailing state-marker colour. Markers are appended as
// " [MARKER]" by AppendMarker/label builders and are never split by truncation.
// Draw splits base/marker so the marker gets its accent colour (P2 V5).
static const char* Style_FindTrailingMarker(const char* s)
{
	if(!s || !s[0]) return NULL;
	const char* last = NULL;
	for(const char* q = s; *q; q++){
		if(q[0] == ' ' && q[1] == '[') last = q;
	}
	if(!last) return NULL;
	if(strcmp(last, " [LOCKED]") == 0) return last;
	if(strcmp(last, " [RESTART]") == 0) return last;
	if(strcmp(last, " [GATED]") == 0) return last;
	if(strcmp(last, " [MODIFIED]") == 0) return last;
	if(strcmp(last, " [RO]") == 0) return last;
	if(strcmp(last, " [OFF]") == 0) return last;
	if(strcmp(last, " [ERROR]") == 0) return last;
	return NULL;
}

static const RGBA& Style_MarkerColor(const char* marker)
{
	const UiPalette& pal = UiSkin_Pal();
	if(marker){
		if(strcmp(marker, " [LOCKED]") == 0) return pal.pink;
		if(strcmp(marker, " [RESTART]") == 0) return pal.peach;
		if(strcmp(marker, " [GATED]") == 0) return pal.aqua;
		if(strcmp(marker, " [MODIFIED]") == 0) return pal.lime;
		if(strcmp(marker, " [RO]") == 0) return pal.textSecondary;
		if(strcmp(marker, " [OFF]") == 0) return pal.peach;
		if(strcmp(marker, " [ERROR]") == 0) return pal.coral;
	}
	return pal.textSecondary;
}
// V5: truncate but keep trailing marker whole (shorten base first).
static void Style_TruncateToWidthKeepMarker(const char* src, char* dst, int dstSize, float maxWidth, float scaleX)
{
	Style_TruncateToWidth(src, dst, dstSize, maxWidth, scaleX);
	if(!src || !dst || dstSize <= 0) return;
	const char* sm = Style_FindTrailingMarker(src);
	if(!sm) return;
	if(Style_FindTrailingMarker(dst)) return; // marker survived
	float markW = Style_MeasureText(sm, dstSize, scaleX);
	float baseBudget = maxWidth - markW;
	if(baseBudget < 0.0f) baseBudget = 0.0f;
	char base[128];
	base[0] = '\0';
	int blen = (int)(sm - src);
	if(blen > (int)sizeof(base) - 1) blen = (int)sizeof(base) - 1;
	if(blen < 0) blen = 0;
	memcpy(base, src, (size_t)blen);
	base[blen] = '\0';
	while(blen > 0 && base[blen - 1] == ' '){ base[--blen] = '\0'; }
	char baseDisp[128];
	baseDisp[0] = '\0';
	Style_TruncateToWidth(base, baseDisp, (int)sizeof(baseDisp), baseBudget, scaleX);
	if(baseDisp[0])
		snprintf(dst, (size_t)dstSize, "%s%s", baseDisp, sm);
	else
		snprintf(dst, (size_t)dstSize, "%s", (sm[0] == ' ') ? (sm + 1) : sm);
	dst[dstSize - 1] = '\0';
	if(Style_MeasureText(dst, dstSize, scaleX) > maxWidth && markW <= maxWidth){
		// Base would not fit: keep marker alone (never split the marker).
		snprintf(dst, (size_t)dstSize, "%s", (sm[0] == ' ') ? (sm + 1) : sm);
		dst[dstSize - 1] = '\0';
	}
}

static void DrawMenuRow(void* self, const NativeMenuItem& it, const char* label, const char* value,
                        bool valueDisabled, bool selected, bool mapLoaded,
                        unsigned char rowKind = RDK_ROW, bool showArrow = false,
                        bool armed = false, float slideY = 0.0f, float alphaT = 1.0f)
{
	if(!self) return;
	if(!(slideY == slideY)) slideY = 0.0f;
	// V9 (D2): page-in slides rows downward (+4 base px); clamp per-row so the
	// Back row at Y=430 keeps its glyph box inside 430..448 during page-in.
	slideY = Style_ClampSlideY((float)it.m_Y, slideY, (float)kStyleBackY);
	unsigned char fontAlign;
	if(it.m_nAlign == kAlignLeft) fontAlign = kFontLeft;
	else if(it.m_nAlign == kAlignRight) fontAlign = kFontRight;
	else fontAlign = kFontCenter;

	const bool isSel = selected && mapLoaded;
	const bool isArmed = armed && isSel;
	const UiPalette& pal = UiSkin_Pal();
	// Base state colours (tokens): selected vi-text-title, normal vi-text-body,
	// group/desc vi-text-secondary, message/disabled vi-text-disabled.
	// V5: armed confirm row uses vi-text-on-solid over the solid cream bar.
	// V7: page-in fades content alpha via alphaT (1.0 outside a page-in).
	RGBA baseRowCol;
	if(isArmed) baseRowCol = pal.textOnSolid;
	else if(rowKind == RDK_GROUP || rowKind == RDK_DESC) baseRowCol = pal.textSecondary;
	else if(rowKind == RDK_MESSAGE) baseRowCol = pal.textDisabled;
	else baseRowCol = isSel ? pal.textTitle : pal.textBody;
	RGBA rowCol = Style_ScaleAlpha(baseRowCol, alphaT);

	int typeId = (rowKind == RDK_GROUP) ? ST_GROUP
	           : (rowKind == RDK_DESC) ? ST_DESC : ST_ROW;
	const StyleTypeToken& tt = Style_TypeToken(typeId);
	float scaleX = tt.scaleX;

	float x = g_stretchX(self, (float)it.m_X);
	float y = g_stretchY(self, (float)it.m_Y + slideY);

	const char* lblSrc = (label && label[0]) ? label : "";
	char safeLbl[192];
	safeLbl[0] = '\0';
	if(lblSrc[0])
		Style_SafeDrawnCopy(safeLbl, (int)sizeof(safeLbl), lblSrc);
	lblSrc = safeLbl;
	char upBuf[96];
	if(rowKind == RDK_GROUP){
		// Uppercase at the format boundary (Style Spec v1 group header).
		Style_UppercaseCopy(upBuf, (int)sizeof(upBuf), lblSrc);
		lblSrc = upBuf;
		// Optional 1 px vi-divider hairline under the group header (page body).
		// V9 (D2): keep the hairline inside the 448 canvas during page-in.
		{
			const int divBaseY = (int)it.m_Y + kStyleGroupDividerDy;
			const float divSlide = Style_ClampSlideY((float)divBaseY, slideY,
				(float)(kStyleCanvasH - kStyleDividerH));
			Style_DrawDivider(self, divBaseY, divSlide, alphaT);
		}
	}

	// Right column only on left-aligned rows (never on centred More/Back rows).
	const bool hasValue = (value && value[0] && it.m_X < (unsigned short)kStyleCenterX);

	// CFont label/value face+scale set before any measurement.
	Style_ApplyType(self, typeId, rowCol);

	// Value first: truncate to the right column cap, then use its measured
	// width so the label keeps a readable gap and can never overlap it.
	// V5: marker-aware truncation keeps trailing [LOCKED/RESTART/GATED/MODIFIED/RO/OFF/ERROR] whole.
	// All budgets/measures are in stretched screen px (GetStringWidth units).
	char valDisp[96];
	valDisp[0] = '\0';
	float valueW = 0.0f;
	if(hasValue){
		// U8: '+' -> " PLUS" before measuring/truncating (hook-glyph safety).
		char safeVal[160];
		safeVal[0] = '\0';
		Style_SafeDrawnCopy(safeVal, (int)sizeof(safeVal), value);
		float valMaxPx = Style_StretchSpanX(self, kStyleValueMaxWidth);
		Style_TruncateToWidthKeepMarker(safeVal, valDisp, (int)sizeof(valDisp), valMaxPx, scaleX);
		valueW = Style_MeasureText(valDisp, (int)sizeof(valDisp), scaleX);
	}

	// Label budget: left rows end before X=520 and before value - gap;
	// centred rows are capped at the 520 px budget (fits inside the bar).
	float maxLabelPx;
	if(it.m_nAlign == kAlignLeft){
		float rightPx = g_stretchX(self, kStyleLabelRightEdge);
		if(valueW > 0.0f){
			float vr = g_stretchX(self, kStyleValueX) - valueW
			         - Style_StretchSpanX(self, kStyleColumnGap);
			if(vr < rightPx) rightPx = vr;
		}
		maxLabelPx = rightPx - x;
	} else {
		maxLabelPx = Style_StretchSpanX(self, kStyleLabelRightEdge);
	}
	if(!(maxLabelPx > 0.0f)) maxLabelPx = 0.0f;

	char lblDisp[128];
	lblDisp[0] = '\0';
	Style_TruncateToWidthKeepMarker(lblSrc, lblDisp, (int)sizeof(lblDisp), maxLabelPx, scaleX);

	// V5: split trailing marker so it draws in its state colour (armed rows
	// stay fully on-solid). Base keeps the row/value colour. Left-align only
	// (centered rows like More/Back never carry markers).
	const char* lblMark = (isArmed || fontAlign != kFontLeft) ? NULL : Style_FindTrailingMarker(lblDisp);
	if(lblMark){
		char lblBase[128];
		int bl = (int)(lblMark - lblDisp);
		if(bl < 0) bl = 0;
		if(bl > (int)sizeof(lblBase) - 1) bl = (int)sizeof(lblBase) - 1;
		memcpy(lblBase, lblDisp, (size_t)bl);
		lblBase[bl] = '\0';
		float baseW = Style_MeasureText(lblBase, (int)sizeof(lblBase), scaleX);
		g_fontSetOrientation(fontAlign);
		Style_ApplyType(self, typeId, rowCol);
		g_fontPrintString(x, y, lblBase);
		Style_ApplyType(self, typeId, Style_ScaleAlpha(Style_MarkerColor(lblMark), alphaT));
		g_fontSetOrientation(fontAlign);
		g_fontPrintString(x + baseW, y, lblMark);
	} else {
		g_fontSetOrientation(fontAlign);
		Style_ApplyType(self, typeId, rowCol);
		g_fontPrintString(x, y, lblDisp);
	}

	if(hasValue && valDisp[0]){
		RGBA valCol = isArmed ? Style_ScaleAlpha(pal.textOnSolid, alphaT)
		            : (valueDisabled ? Style_ScaleAlpha(pal.textDisabled, alphaT) : rowCol);
		const char* valMark = isArmed ? NULL : Style_FindTrailingMarker(valDisp);
		if(valMark){
			char vBase[96];
			int vb = (int)(valMark - valDisp);
			if(vb < 0) vb = 0;
			if(vb > (int)sizeof(vBase) - 1) vb = (int)sizeof(vBase) - 1;
			memcpy(vBase, valDisp, (size_t)vb);
			vBase[vb] = '\0';
			float markW = Style_MeasureText(valMark, (int)sizeof(valDisp), scaleX);
			Style_ApplyType(self, ST_VALUE, valCol);
			g_fontSetOrientation(kFontRight);
			g_fontPrintString(g_stretchX(self, kStyleValueX) - markW, y, vBase);
			Style_ApplyType(self, ST_VALUE, Style_ScaleAlpha(Style_MarkerColor(valMark), alphaT));
			g_fontSetOrientation(kFontRight);
			g_fontPrintString(g_stretchX(self, kStyleValueX), y, valMark);
		} else {
			Style_ApplyType(self, ST_VALUE, valCol);
			g_fontSetOrientation(kFontRight);
			g_fontPrintString(g_stretchX(self, kStyleValueX), y, valDisp);
		}
	}

	// Native arrow: only the screen-27 entry row on V skin (page rows use the bar).
	// SA-classic: also show arrow on selected page rows (pre-V1 feel) while keeping
	// the subtle bar/geometry unchanged.
	const bool showArrowEffective = showArrow || (!UiSkin_IsV() && rowKind == RDK_ROW);
	if(showArrowEffective && isSel && lblDisp[0] && rowKind == RDK_ROW)
		DrawSelectionArrow(self, x, y, it.m_nAlign, lblDisp);
}

// ---- A9 marker helpers + row-flag receipt --------------------------------
// Append " <marker>" to a value buffer without ever cutting the marker in
// half: the caller's 96-byte value buffer reserves marker room, a too-long
// value is shortened instead, and the result is always NUL-terminated.
static void AppendMarker(char* buf, int n, const char* marker)
{
	if(!buf || n <= 0) return;
	buf[n - 1] = '\0';
	if(!marker || !marker[0]) return;
	int mlen = 0;
	while(mlen < 32 && marker[mlen]) mlen++;
	const int add = mlen + 1; // ' ' + marker
	if(add + 1 > n) return;   // cannot fit whole: drop it, never truncate it
	int len = 0;
	while(len < n - 1 && buf[len]) len++;
	while(len > 0 && buf[len - 1] == ' ') len--;
	if(len + add > n - 1) len = n - 1 - add;
	if(len < 0) len = 0;
	buf[len] = ' ';
	memcpy(buf + len + 1, marker, (size_t)mlen);
	buf[len + 1 + mlen] = '\0';
}



// Bounded first-seen table (64 slots, stack-static, no heap) for the
// `[NativeMenu] row flags` receipt: at most one line per key and never more
// than 64 lines per session, so the draw loop cannot flood the log.
static DWORD s_flagSeenHash[64];
static int s_flagSeenCount = 0;
static bool FlagReceiptFirstSeen(const char* key)
{
	if(!key || !key[0]) return false;
	DWORD h = 2166136261u;
	for(const unsigned char* p = (const unsigned char*)key; *p; p++){
		h ^= (DWORD)*p;
		h *= 16777619u;
	}
	for(int i = 0; i < s_flagSeenCount; i++)
		if(s_flagSeenHash[i] == h) return false;
	if(s_flagSeenCount >= (int)(sizeof(s_flagSeenHash) / sizeof(s_flagSeenHash[0])))
		return false;
	s_flagSeenHash[s_flagSeenCount++] = h;
	return true;
}

static bool IsOurAdvRow(const NativeMenuItem& it)
{
	return it.m_nActionType == kActMenu &&
	       it.m_szName[0] == '\0' &&
	       it.m_nType == kTypeEnter &&
	       it.m_nTargetMenu == (char)kScreenDisplay &&
	       it.m_nAlign == kAlignCenter;
}

// V5 (P2): read-only armed-confirm probe for the selected row (draw/input).
// Uses existing press-twice state; no writes, no clock writes.
static bool IsArmedConfirmRow(const PageItem& pi, int itemIndex)
{
	if(pi.kind == IK_PRESET_ROW) return PresetConfirmArmed((int)pi.rowIndex);
	if(IsResetConfirmItemKind(pi.kind)){
		int rck = (int)ResetKindForItem(pi.kind);
		return ResetConfirmArmed(rck, 0, itemIndex);
	}
	if(pi.kind == IK_NAMED_ROW){
		return NamedConfirmArmed((int)NACK_LOAD, itemIndex);
	}
	return false;
}

// V7 (P3): input-path clock sync helper. Called ONLY from the input hook /
// click-free action paths (never draw): reads the live cursor + arm state and
// writes the POD motion clocks via StyleClocks_OnInput.
static void StyleClocks_SyncInput(void* self, int itemIndex)
{
	(void)self;
	int ri = itemIndex;
	if(ri < 0) ri = 0;
	if(ri > 11) ri = 11;
	bool armed = false;
	if(g_pageActive && ri < g_itemCount && ri < 12){
		__try { armed = IsArmedConfirmRow(g_items[ri], ri); }
		__except(EXCEPTION_EXECUTE_HANDLER) { armed = false; }
	}
	StyleClocks_OnInput(GetTickCount(), RowY(ri), armed);
}

// V7 (P3): accept kinds whose press arms/disarms a confirm or applies a
// value edit (the only accepts that write motion clocks beyond page rebuilds).
static bool Style_AcceptChangesState(unsigned char kind)
{
	switch(kind){
	case IK_PRESET_ROW:
	case IK_RESET_ALL:
	case IK_NAMED_ROW:
		return true;
	default:
		return false;
	}
}

// ---- P3 (V8): V-skin backdrop ---------------------------------------------
// Drawn as the FIRST draw op of NativeMenu_DrawPage: vanilla DrawBackground
// has already painted black + back7 before our hook, and the shell chrome /
// selection bar / rows / helper text are drawn afterwards, so the backdrop
// never covers anything needed. V skin only (UiSkin_IsV); SA-classic returns
// immediately and keeps the vanilla navy/black frame with no backdrop. Never
// writes m_BackgroundSprite / 0xBA8298 / m_aFrontEndSprites; only
// Style_DrawRect (CSprite2d::DrawRect 0x727B60 wrapper, clamped, SEH). No
// heap, no statics mutated, no clock/Config/INI writes, no COM, deterministic.
static RGBA Style_BackdropBandColor(int i)
{
	if(i < 0) i = 0;
	if(i >= kStyleBackdropBands) i = kStyleBackdropBands - 1;
	float t = (kStyleBackdropBands > 1)
		? (float)i / (float)(kStyleBackdropBands - 1) : 0.0f;
	RGBA c;
	const UiPalette& pal = UiSkin_Pal();
	if(t <= kStyleDuskMidT){
		float u = (kStyleDuskMidT > 0.0f) ? (t / kStyleDuskMidT) : 1.0f;
		c = Style_BlendColor(pal.duskTop, pal.night, u);
	}else{
		float span = 1.0f - kStyleDuskMidT;
		float u = (span > 0.0f) ? ((t - kStyleDuskMidT) / span) : 1.0f;
		c = Style_BlendColor(pal.night, pal.duskBottom, u);
	}
	c.a = 255; // alpha-opaque band
	return c;
}

// Bottom-right sunset wash band j (0..11): #F76685 (ramp coral) -> #FF914D
// (rail orange) across the wash, alpha ramps 3..40/255 (<= 16%, strongest at
// the bottom-right corner).
static RGBA Style_WashBandColor(int j)
{
	if(j < 0) j = 0;
	if(j >= kStyleWashBands) j = kStyleWashBands - 1;
	float u = (kStyleWashBands > 1)
		? (float)j / (float)(kStyleWashBands - 1) : 1.0f;
	const UiPalette& pal = UiSkin_Pal();
	RGBA c = Style_BlendColor(pal.underline[1], pal.rail[2], u);
	int a = (int)((float)kStyleWashMaxAlpha *
		((float)(j + 1) / (float)kStyleWashBands) + 0.5f);
	if(a < 0) a = 0;
	if(a > kStyleWashMaxAlpha) a = kStyleWashMaxAlpha;
	c.a = (unsigned char)a;
	return c;
}

static void Style_DrawBackdropV8(void* self)
{
	if(!self) return;
	if(!UiSkin_IsV()) return; // SA-classic: vanilla navy/black frame, no backdrop
	__try {
		float cx0 = g_stretchX(self, 0.0f);
		float cx1 = g_stretchX(self, (float)kStyleCanvasW);
		float cy0 = g_stretchY(self, 0.0f);
		float cy1 = g_stretchY(self, (float)kStyleCanvasH);
		if(!(cx0 == cx0) || !(cx1 == cx1) || !(cy0 == cy0) || !(cy1 == cy1)) return;
		float cw = cx1 - cx0;
		float ch = cy1 - cy0;
		if(!(cw > 0.0f) || !(ch > 0.0f)) return;

		// 1. Full-canvas vi-night fill {0,0,640,448} (visually replaces black +
		// back7 drawn by DrawBackground; sprites untouched).
		Style_DrawRect(cx0, cy0, cw, ch, UiSkin_Pal().night);

		// 2. 24 horizontal dusk bands with integer base edges covering 0..448
		// seamlessly: #1F1F38 (top) -> #0D0C1A (~55%) -> #0C0D1B (bottom).
		for(int i = 0; i < kStyleBackdropBands; i++){
			int yb0 = (kStyleCanvasH * i) / kStyleBackdropBands;
			int yb1 = (kStyleCanvasH * (i + 1)) / kStyleBackdropBands;
			if(yb0 < 0) yb0 = 0;
			if(yb1 > kStyleCanvasH) yb1 = kStyleCanvasH;
			if(yb1 <= yb0) continue;
			float sy0 = g_stretchY(self, (float)yb0);
			float sy1 = g_stretchY(self, (float)yb1);
			float sh = sy1 - sy0;
			if(!(sh > 0.0f)) continue;
			Style_DrawRect(cx0, sy0, cw, sh, Style_BackdropBandColor(i));
		}
		// U8: band colours resolve through the active palette tokens.
		// (Style_BackdropBandColor below reads the same V token values.)

		// 3. 12 vertical sunset wash bands bottom-right (X 360..640, Y 260..448),
		// alpha <= 16%; subtle, keeps vi-night dominant.
		float wy0 = g_stretchY(self, (float)kStyleWashY0);
		float wy1 = g_stretchY(self, (float)kStyleWashY1);
		float wh = wy1 - wy0;
		if(wh > 0.0f){
			for(int j = 0; j < kStyleWashBands; j++){
				int xb0 = kStyleWashX0 + ((kStyleWashX1 - kStyleWashX0) * j) / kStyleWashBands;
				int xb1 = kStyleWashX0 + ((kStyleWashX1 - kStyleWashX0) * (j + 1)) / kStyleWashBands;
				if(xb0 < 0) xb0 = 0;
				if(xb1 > kStyleCanvasW) xb1 = kStyleCanvasW;
				if(xb1 <= xb0) continue;
				float sx0 = g_stretchX(self, (float)xb0);
				float sx1 = g_stretchX(self, (float)xb1);
				float sw = sx1 - sx0;
				if(!(sw > 0.0f)) continue;
				Style_DrawRect(sx0, wy0, sw, wh, Style_WashBandColor(j));
			}
		}

		// 4. 6-segment 2 px sunset keyline at the canvas top edge (Y=0..2);
		// integer base X segments summing to 640, 1-2 px on tiny scales too.
		float ky0 = g_stretchY(self, 0.0f);
		float ky1 = g_stretchY(self, (float)kStyleKeylineH);
		float kh = ky1 - ky0;
		if(kh < 1.0f) kh = 1.0f; // never vanish on tiny scales
		for(int s = 0; s < kStyleKeylineSegs && s < 6; s++){
			int xb0 = (kStyleCanvasW * s) / kStyleKeylineSegs;
			int xb1 = (kStyleCanvasW * (s + 1)) / kStyleKeylineSegs;
			if(xb0 < 0) xb0 = 0;
			if(xb1 > kStyleCanvasW) xb1 = kStyleCanvasW;
			if(xb1 <= xb0) continue;
			float sx0 = g_stretchX(self, (float)xb0);
			float sx1 = g_stretchX(self, (float)xb1);
			float sw = sx1 - sx0;
			if(!(sw > 0.0f)) continue;
			Style_DrawRect(sx0, ky0, sw, kh, kStyleSunsetRamp[s].colour);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

static void NativeMenu_DrawPage(void* self, int drawTitle)
{
	if(!self || !g_pageActive) return;
	if(CurrentScreenOf(self) != (unsigned char)kScreenDisplay) return;

	// A15 (ch 86 step 1): state repair only — if the page token changed
	// (config slot/INI slot, row count, section count) rebuild in place
	// before reading g_items. Draw never writes Config/INI. V9 (D3 accepted):
	// on a stale token only, this can transitively reach
	// RebuildPage -> StyleClocks_OnRebuild (state repair, not per frame).
	EnsurePageFresh();
	NativeMenu_SkinReceiptMaybe();

	// V7 (P3): draw-side motion reads only (no clock writes in draw). pageT is
	// the 120 ms page-in ease: alpha 0->255 and a 4 base px upward slide.
	// Zeroed clocks / SA-classic snap to 1.0 (full alpha, no slide).
	const DWORD nowMs = GetTickCount();
	const bool styleMotion = UiSkin_IsV();
	float pageT = styleMotion ? StyleClocks_PageT(nowMs) : 1.0f;
	if(!(pageT == pageT)) pageT = 1.0f;
	pageT = Style_ClampFloat(pageT, 0.0f, 1.0f);
	const float slideBase = styleMotion ? (1.0f - pageT) * (float)kStylePageSlideY : 0.0f;
	const float contentAlpha = styleMotion ? pageT : 1.0f;

	MenuBaseFontSetup();
	// P3 (V8): V-skin backdrop first — vi-night fill + 24 dusk bands + 12-band
	// bottom-right sunset wash (<=16% alpha) + 6-segment top keyline. Drawn
	// before chrome/bar/rows/helper so nothing drawn later is covered; rects
	// only via Style_DrawRect (no sprite/state/clock writes). SA-classic skips.
	Style_DrawBackdropV8(self);
	// P2 (V4): shell chrome — eyebrow + text-only bundle mark (Y=14..46),
	// Pricedown page title (40,26) max 480 px, read-only 3-segment breadcrumb
	// strip (40,62) + 2 px sunset underline (Y=74..76). Ends at Y=76 before the
	// row grid (row 0 Y=100, bar top 97). Same drawTitle gate as the old title.
	if(drawTitle)
		Style_DrawShellChrome(self, g_pageTitle, slideBase, contentAlpha);

	NativeMenuScreen* scr = ScreenAt(kScreenDisplay);
	if(!SafeReadableSpan((DWORD)scr, sizeof(NativeMenuScreen))) return;

	int currentItem = CurrentItemOf(self);
	if(currentItem < 0) currentItem = 0; // A15: clamp after rebuild (no write in draw)
	if(g_itemCount > 0 && currentItem >= g_itemCount) currentItem = g_itemCount - 1;
	bool mapLoaded = MapLoadedOf(self);
	int n = g_itemCount;
	if(n > 12) n = 12;

	// P1 (V2) + P2 (V5): wide selection bar prepass — every rect (bar + 3 px
	// rail) is drawn before any row text. Selection gating matches the row loop:
	// non-selectable/message rows get no bar, m_bMapLoaded gates selection
	// exactly like the retired page-row arrow. V5: armed confirm rows draw the
	// solid vi-selected-solid bar (text flips to vi-text-on-solid in DrawMenuRow).
	if(mapLoaded && currentItem >= 0 && currentItem < n){
		const PageItem& spi = g_items[currentItem];
		const NativeMenuItem& sit = scr->m_aItems[currentItem];
		bool spNonSel = (spi.kind == IK_MESSAGE || IsNonSelectableItemKind(spi.kind));
		if(!spNonSel && sit.m_nActionType != 0){
			bool armedNow = IsArmedConfirmRow(spi, currentItem);
			// V7: 140 ms ease-out bar slide (snaps on >3 rows / page change /
			// rebuild) + 4 px page-in slide; 90 ms armed fill blend.
			float barRowY = (float)sit.m_Y;
			float armedT;
			if(styleMotion){
				barRowY = StyleClocks_BarY(nowMs, (int)sit.m_Y) + slideBase;
				// V9 (D2): clamp the slid bar row to the row grid bottom so the
				// Back row bar stays 427..448 during page-in (bottom clamp in
				// Style_DrawSelectionBar also caps at 448).
				if(barRowY > (float)kStyleBackY) barRowY = (float)kStyleBackY;
				armedT = StyleClocks_ArmedT(nowMs, armedNow);
			}else{
				armedT = armedNow ? 1.0f : 0.0f;
			}
			Style_DrawSelectionBar(self, barRowY, armedNow, armedT, contentAlpha);
		}
	}
	// P2 (V4): footer divider — 1 px vi-divider at Y=424 spanning the safe
	// width (X=40..604), drawn before row text. Sits 2 px above the Back bar
	// top (Y=427) and 3 px above the Back glyph box (Y=430).
	Style_DrawDivider(self, kStyleFooterDividerY, slideBase, contentAlpha);

	for(int i = 0; i < n; i++){
		const PageItem& pi = g_items[i];
		const NativeMenuItem& it = scr->m_aItems[i];
		if(it.m_nActionType == 0) break;

		const char* label = (pi.label && pi.label[0]) ? pi.label : "";
		char lblBuf[64];
		lblBuf[0] = '\0';
		char valBuf[96];
		valBuf[0] = '\0';
		const char* value = NULL;
		bool valueDisabled = false;
		if(pi.kind == IK_PRESET_ROW){
			if(PresetConfirmArmed((int)pi.rowIndex))
				snprintf(lblBuf, sizeof(lblBuf), "%.44s [press again]", label);
			else
				snprintf(lblBuf, sizeof(lblBuf), "%.60s", label);
			lblBuf[sizeof(lblBuf) - 1] = '\0';
			label = lblBuf;
		} else if(pi.kind == IK_RESET_ALL){
			if(ResetConfirmArmed((int)RCK_ALL, 0, i))
				snprintf(lblBuf, sizeof(lblBuf), "%.44s [press again]", label);
			else
				snprintf(lblBuf, sizeof(lblBuf), "%.60s", label);
			lblBuf[sizeof(lblBuf) - 1] = '\0';
			label = lblBuf;
		} else if(pi.kind == IK_NAMED_ROW){
			if(NamedConfirmArmed((int)NACK_LOAD, i))
				snprintf(lblBuf, sizeof(lblBuf), "%.44s [press again]", label);
			else
				snprintf(lblBuf, sizeof(lblBuf), "%.60s", label);
			lblBuf[sizeof(lblBuf) - 1] = '\0';
			label = lblBuf;
		}
		if(pi.kind == IK_SETTING){
			void* row = ResolvePageRow(pi);
			if(row){
				// A9 visuals (ch 80 step 2): hard override -> disabled
				// effective value + " [LOCKED]"; read-only -> core's " [RO]" +
				// disabled; inactive gate -> stays editable, dim value +
				// " [GATED]"; restart -> label suffix " [RESTART]". V5 adds
				// [MODIFIED] (changed, editable) and marker accent colours.
				// No colour-only signalling; full reason text lives in the ImGui editor.
				char eff[64];
				eff[0] = '\0';
				char why[160];
				why[0] = '\0';
				char gateWhy[160];
				gateWhy[0] = '\0';
				int hard = 0, ro = 0, gate = 0, restart = 0;
				__try {
					hard = NativeBridge_RowHardOverride(row, eff, (int)sizeof(eff),
						why, (int)sizeof(why));
					restart = NativeBridge_RowNeedsRestart(row);
					gate = NativeBridge_RowInactiveReason(row, gateWhy, (int)sizeof(gateWhy));
					if(hard){
						snprintf(valBuf, sizeof(valBuf), "%s", eff[0] ? eff : "?");
						valBuf[sizeof(valBuf) - 1] = '\0';
						AppendMarker(valBuf, (int)sizeof(valBuf), "[LOCKED]");
						valueDisabled = true;
					} else {
						bool isRo = false;
						FormatRowValue(row, valBuf, (int)sizeof(valBuf), &isRo);
						if(isRo){
							ro = 1;
							valueDisabled = true; // core already appended " [RO]"
						} else if(gate){
							AppendMarker(valBuf, (int)sizeof(valBuf), "[GATED]");
							valueDisabled = true; // dim value only; row stays editable
						}
						// A18 (ch 50): water style-profile override lock marker.
						// A19 (ch 53): same marker for the Vehicle reflection
						// style-profile overrides (ReflectionFieldOverridden).
						// V5: [LOCKED] (vi-pink) replaces legacy [lock]. Read-only config
						// probes, SEH-fenced, no write in draw.
						int wlock = 0;
						__try {
							wlock = NativeBridge_RowWaterOverride(row);
							if(!wlock)
								wlock = NativeBridge_RowReflectionOverride(row);
						} __except(EXCEPTION_EXECUTE_HANDLER) { wlock = 0; }
						if(wlock)
							AppendMarker(valBuf, (int)sizeof(valBuf), "[LOCKED]");
						// V5: [MODIFIED] (vi-lime) on editable changed rows (no lock/gate/ro).
						if(!isRo && !gate && !wlock){
							int changed = 0;
							__try { changed = NativeBridge_RowIsChanged(row); } __except(EXCEPTION_EXECUTE_HANDLER) { changed = 0; }
							if(changed)
								AppendMarker(valBuf, (int)sizeof(valBuf), "[MODIFIED]");
						}
					}
				} __except(EXCEPTION_EXECUTE_HANDLER) {
					valBuf[0] = '\0';
					valueDisabled = false;
				}
				if(restart && label[0]){
					snprintf(lblBuf, sizeof(lblBuf), "%.52s [RESTART]", label);
					lblBuf[sizeof(lblBuf) - 1] = '\0';
					label = lblBuf;
				}
				value = valBuf;
				const char* key = NULL;
				__try { key = NativeBridge_RowKey(row); } __except(EXCEPTION_EXECUTE_HANDLER) { key = NULL; }
				if((ro || hard || gate || restart) && key && key[0]){
					char keyBuf[48];
					snprintf(keyBuf, sizeof(keyBuf), "%s", key);
					keyBuf[sizeof(keyBuf) - 1] = '\0';
					if(FlagReceiptFirstSeen(keyBuf))
						dbglog("[NativeMenu] row flags key=%s ro=%d ovr=%d gate=%d restart=%d",
							keyBuf, ro, hard, gate, restart);
				}
			} else {
				strncpy(valBuf, "?", sizeof(valBuf) - 1);
				valBuf[sizeof(valBuf) - 1] = '\0';
				value = valBuf;
				valueDisabled = true;
			}
		}

		// A12 (ch 83 step 5) + P1 (V2): group headers / description are
		// never selected and use the Style Spec v1 secondary typography
		// (group 0.52/0.80 uppercase + hairline; desc FONT_SUBTITLES
		// 0.46/0.85); messages use vi-text-disabled. No bar, no arrow.
		bool nonSelectable = (pi.kind == IK_MESSAGE ||
		                      IsNonSelectableItemKind(pi.kind));
		bool selected = (currentItem == i) && !nonSelectable;
		unsigned char rowKind = (pi.kind == IK_GROUP) ? (unsigned char)RDK_GROUP
		                      : (pi.kind == IK_DESC) ? (unsigned char)RDK_DESC
		                      : (pi.kind == IK_MESSAGE) ? (unsigned char)RDK_MESSAGE
		                      : (unsigned char)RDK_ROW;
		bool armedRow = selected && IsArmedConfirmRow(pi, i);
		DrawMenuRow(self, it, label, value, valueDisabled, selected, mapLoaded,
			rowKind, false, armedRow, slideBase, contentAlpha);
	}

	// Helper footer catalogue (ch 80 step 4): vanilla key-driven helper text
	// only, no custom help bar in y>427,x>520. Selected item action:
	// Back(action 2, type 11) -> FEH_BPO; More/category/section/action rows
	// (action 5, type 11) -> FEH_JMP; setting/message rows (type 12,
	// unknown action 102 -> default) -> FET_MIG. Same tail call as
	// DrawStandardMenus for the screens in its helper list.
	__try { g_displayHelperText(self, NULL); } __except(EXCEPTION_EXECUTE_HANDLER) {}
}

static void NativeMenu_DrawAdvRow(void* self)
{
	if(!self) return;
	if(CurrentScreenOf(self) != (unsigned char)kScreenAdvanced) return;
	NativeMenuScreen* scr = ScreenAt(kScreenAdvanced);
	if(!SafeReadableSpan((DWORD)scr, sizeof(NativeMenuScreen))) return;
	const NativeMenuItem& it = scr->m_aItems[kAdvSkyRowIndex];
	if(!IsOurAdvRow(it)) return;
	bool selected = (CurrentItemOf(self) == kAdvSkyRowIndex);
	bool mapLoaded = MapLoadedOf(self);
	// P1 (V2): same wide bar when focused; the native sprite-0 arrow stays
	// on this screen-27 entry row only (showArrow=true).
	if(selected && mapLoaded && it.m_nActionType != 0)
		Style_DrawSelectionBar(self, (float)it.m_Y, false, 0.0f, 1.0f);
	DrawMenuRow(self, it, kAdvSkyLabel, NULL, false, selected, mapLoaded,
		RDK_ROW, true);
}

// ---- page transitions ----------------------------------------------------
static void MenuSwitchSideEffects(void* self)
{
	// SwitchToNewScreen prologue side effects (0x573689-0x57369B).
	if(!self) return;
	__try {
		*(volatile signed char*)((DWORD)self + kOffControllerError) = 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		NativeMenu_StepReceipt("MenuSwitchSideEffects.ctrlErr.seh", 0, 0);
	}
	__try {
		if(g_resetHelperText)
			g_resetHelperText(self);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		NativeMenu_StepReceipt("MenuSwitchSideEffects.resetHelper.seh", 0, 0);
	}
}

// A15 (ch 86 step 4): leaving DISPLAY copies prefs AA / video mode into the
// display fields exactly once per page session (vanilla SwitchToNewScreen
// behaviour); SEH-fenced, screen/page-flag guarded, never writes config.
static void ApplyDisplayPrefsCopyOnce(void* self)
{
	if(!self || s_displayCopyDone) return;
	s_displayCopyDone = true;
	__try {
		if(SafeReadableSpan((DWORD)self + kOffPrefsAA, sizeof(int)) &&
		   SafeReadableSpan((DWORD)self + kOffPrefsVideoMode, sizeof(int))){
			*(int*)((DWORD)self + kOffDisplayAA) = *(int*)((DWORD)self + kOffPrefsAA);
			*(int*)((DWORD)self + kOffDisplayVideoMode) = *(int*)((DWORD)self + kOffPrefsVideoMode);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// A15 (ch 86 step 4): unified stale-page cleanup (page flag set while the
// current screen is no longer DISPLAY): restore slot 4, copy prefs->display
// once, drop page state, log a bounded state-change receipt.
static void StaleResetPage(void* self, int screen)
{
	RestoreSlot4Backup(); // restores table + clears active/stack (A15)
	ApplyDisplayPrefsCopyOnce(self);
	g_pageActive = false;
	ClearPageStack();
	if(dbglog_throttle("NativeMenu.stale_reset"))
		dbglog("[NativeMenu] stale reset screen=%d", screen);
}

static void OpenNativeRoot(void* self)
{
	NativeMenu_StepReceipt("OpenNativeRoot.enter", (int)(self != NULL), g_pageActive ? 1 : 0);
	__try {
		s_displayCopyDone = false; // A15: new page session re-arms the prefs copy
		NativeMenu_StepReceipt("OpenNativeRoot.backup.begin", 0, 0);
		SaveSlot4Backup();
		NativeMenu_StepReceipt("OpenNativeRoot.backup.done", s_slot4BackupValid ? 1 : 0, 0);
		if(!s_slot4BackupValid){
			NativeMenu_StepReceipt("OpenNativeRoot.fail_closed.no_backup", 0, 0);
			return; // A15 (ch 86/95): fail closed — never rewrite slot 4 without a backup
		}

		ClearPageStack();
		PageState ps;
		memset(&ps, 0, sizeof(ps));
		ps.type = PT_ROOT;
		ps.cat = 0;
		ps.section = -1;
		ps.rowOffset = 0;
		ps.parentItem = 0;
		PushPageState(ps);
		g_pageActive = false; // only set true after table+screen are ready
		ResetInputState(); // A14: page open clears debounce + repeat state
		NativeMenu_StepReceipt("OpenNativeRoot.state_ready", g_pageStackTop, g_itemCount);

		RebuildPage();
		NativeMenu_StepReceipt("OpenNativeRoot.rebuild_done", g_itemCount, NativeBridge_SectionCount());

		MenuSwitchSideEffects(self);
		NativeMenu_StepReceipt("OpenNativeRoot.side_effects_done", 0, 0);

		if(self){
			__try {
				unsigned char cur = *(unsigned char*)((DWORD)self + kOffCurrentScreen);
				*(unsigned char*)((DWORD)self + kOffPrevScreen) = cur;
				*(unsigned char*)((DWORD)self + kOffCurrentScreen) = (unsigned char)kScreenDisplay;
				*(int*)((DWORD)self + kOffCurrentItem) = 0;
				g_pageActive = true; // set after screen switch to avoid stale-reset window
				NativeMenu_StepReceipt("OpenNativeRoot.screen_switched", (int)cur, kScreenDisplay);
			} __except(EXCEPTION_EXECUTE_HANDLER) {
				NativeMenu_StepReceipt("OpenNativeRoot.screen_switch.seh", 0, 0);
				// Fail closed: do not leave half-switched state active.
				__try { RestoreSlot4Backup(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
				g_pageActive = false;
				ClearPageStack();
				return;
			}
		} else {
			NativeMenu_StepReceipt("OpenNativeRoot.fail_closed.null_self", 0, 0);
			__try { RestoreSlot4Backup(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
			g_pageActive = false;
			ClearPageStack();
			return;
		}

		// V7 (P3): root page open — cursor is row 0 after RebuildPage; bar snaps.
		if(self){
			__try { StyleClocks_OnPageOpen(GetTickCount(), RowY(0)); }
			__except(EXCEPTION_EXECUTE_HANDLER) {
				NativeMenu_StepReceipt("OpenNativeRoot.clock.seh", 0, 0);
			}
		}
		__try { NativeMenu_SkinReceiptMaybe(); }
		__except(EXCEPTION_EXECUTE_HANDLER) {
			NativeMenu_StepReceipt("OpenNativeRoot.skin.seh", 0, 0);
		}
		if(dbglog_throttle("NativeMenu.page")){
			char crumbs[96];
			crumbs[0] = '\0';
			__try { BuildCrumbs(crumbs, (int)sizeof(crumbs)); }
			__except(EXCEPTION_EXECUTE_HANDLER) { strncpy(crumbs, "?", sizeof(crumbs)-1); crumbs[sizeof(crumbs)-1] = '\0'; }
			dbglog("[NativeMenu] page open name=ROOT sections=%d rows=registry crumbs=%s ui_preset=%s",
				NativeBridge_SectionCount(), crumbs, (UiSkin_IsV() ? "V" : "SA"));
		}
		NativeMenu_StepReceipt("OpenNativeRoot.ok", g_itemCount, g_pageStackTop);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		NativeMenu_StepReceipt("OpenNativeRoot.seh", g_pageActive ? 1 : 0, g_pageStackTop);
		__try { RestoreSlot4Backup(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		g_pageActive = false;
		__try { ClearPageStack(); } __except(EXCEPTION_EXECUTE_HANDLER) { g_pageStackTop = 0; }
	}
}

static void ClosePageToAdvanced(void* self)
{
	RestoreSlot4Backup(); // restores table + clears active/stack (A15)
	g_pageActive = false;
	ClearPageStack();
	MenuSwitchSideEffects(self);
	if(self){
		// vanilla SwitchToNewScreen: leaving DISPLAY copies prefs -> display AA / video mode (once)
		if(CurrentScreenOf(self) == (unsigned char)kScreenDisplay)
			ApplyDisplayPrefsCopyOnce(self);
		*(unsigned char*)((DWORD)self + kOffPrevScreen) = *(unsigned char*)((DWORD)self + kOffCurrentScreen);
		*(unsigned char*)((DWORD)self + kOffCurrentScreen) = (unsigned char)kScreenAdvanced;
		*(int*)((DWORD)self + kOffCurrentItem) = kAdvSkyRowIndex;
	}
	if(dbglog_throttle("NativeMenu.page"))
		dbglog("[NativeMenu] page close -> screen=%d item=%d", kScreenAdvanced, kAdvSkyRowIndex);
}

static void BuildScreenFromItems(void)
{
	NativeMenuScreen scr;
	memset(&scr, 0, sizeof(scr));
	strncpy(scr.m_szTitleName, "FEH_DIS", 7);
	scr.m_szTitleName[7] = '\0';
	scr.m_nParentMenu = (char)kScreenAdvanced;
	scr.m_nStartEntry = (char)kAdvSkyRowIndex; // vanilla GO_BACK fallback lands on SkyGFX+ row

	int n = g_itemCount;
	if(n > 12) n = 12;
	for(int i = 0; i < n; i++){
		const PageItem& pi = g_items[i];
		NativeMenuItem it;
		memset(&it, 0, sizeof(it));
		it.m_szName[0] = '\0';
		it.m_Y = (unsigned short)RowY(i);
		if(pi.kind == IK_SETTING || pi.kind == IK_MESSAGE){
			it.m_nActionType = kActRow;
			it.m_nType = kTypeOption;
			it.m_nTargetMenu = 0;
			it.m_X = (unsigned short)kRowX;
			it.m_nAlign = kAlignLeft;
		} else if(pi.kind == IK_GROUP || pi.kind == IK_DESC){
			// A12 (ch 83 steps 2, 6): non-selectable heading/desc row. Vanilla
			// navigation (Input.cpp:248-285) skips MENU_ACTION_SKIP(20) on
			// Up/Down; TI_ENTER(11) keeps the row-type contract; explicit X/Y;
			// accept/L/R are swallowed by the input handler.
			it.m_nActionType = kActSkip;
			it.m_nType = kTypeEnter;
			it.m_nTargetMenu = 0;
			it.m_X = (unsigned short)kRowX;
			it.m_nAlign = kAlignLeft;
		} else if(pi.kind == IK_BACK){
			it.m_nActionType = kActBack;
			it.m_nType = kTypeEnter;
			it.m_nTargetMenu = 0;
			it.m_X = (unsigned short)kCenterX;
			it.m_nAlign = kAlignCenter;
		} else {
			// submenu/action row: vanilla MENU_ACTION_MENU (helper text: ENTER MENU);
			// target DISPLAY so an unhooked vanilla fallback restores cleanly.
			it.m_nActionType = kActMenu;
			it.m_nType = kTypeEnter;
			it.m_nTargetMenu = (char)kScreenDisplay;
			it.m_X = (unsigned short)kCenterX;
			it.m_nAlign = kAlignCenter;
		}
		scr.m_aItems[i] = it;
	}
	SafeWriteBytes(kScreenDisplayAddr, &scr, sizeof(scr));
	InvalidateMenuOptionCache();
}

static void RebuildPage(void)
{
	__try {
		BuildCurrentPageItems();
		BuildScreenFromItems();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_itemCount = 0;
		SetRootTitle();
		AddItem(IK_BACK, "Back");
		__try { BuildScreenFromItems(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	CapturePageToken(); // A15 (ch 86 step 1): record the token used for this build
	// V7 (P3): rebuild snaps the selection bar and restarts the 120 ms page-in.
	// The cursor is set by the caller after RebuildPage on most paths, so the
	// selected row Y is filled by the next input sync (safe snap when unknown).
	StyleClocks_OnRebuild(GetTickCount(), -1);
}

// ---- input ---------------------------------------------------------------
static bool HandleAcceptOnItem(void* self, int itemIndex, const PageItem& pi)
{
	// Any non-reset-confirm accept disarms a pending reset confirm.
	if(!IsResetConfirmItemKind(pi.kind))
		ClearResetConfirm();
	// Same for the named-config confirm (A13).
	if(!IsNamedConfirmItemKind(pi.kind))
		ClearNamedConfirm();
	switch(pi.kind){
	case IK_MORE: {
		PageState* cur = CurPage();
		if(!cur) return true;
		PageState next = *cur;
		next.rowOffset = pi.rowIndex;
		next.parentItem = (short)itemIndex;
		PushPageState(next);
		RebuildPage();
		// A12 (ch 83 step 5): skip leading heading/desc rows on the new page.
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = FirstSelectableItemIndex();
		if(dbglog_throttle("NativeMenu.page")){
			char crumbs[96];
			crumbs[0] = '\0';
			BuildCrumbs(crumbs, (int)sizeof(crumbs));
			dbglog("[NativeMenu] page open name=%s (more) crumbs=%s",
				g_pageName[0] ? g_pageName : "?", crumbs);
		}
		return true;
	}
	case IK_OPEN_CATEGORY: {
		PageState next;
		memset(&next, 0, sizeof(next));
		next.type = PT_CATEGORY;
		next.cat = (unsigned char)pi.cat;
		next.section = -1;
		next.rowOffset = 0;
		next.parentItem = (short)itemIndex;
		PushPageState(next);
		RebuildPage();
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = 0;
		if(dbglog_throttle("NativeMenu.page")){
			char crumbs[96];
			crumbs[0] = '\0';
			BuildCrumbs(crumbs, (int)sizeof(crumbs));
			dbglog("[NativeMenu] page open category=%s crumbs=%s",
				g_pageName[0] ? g_pageName : "?", crumbs);
		}
		return true;
	}
	case IK_OPEN_SECTION: {
		PageState next;
		memset(&next, 0, sizeof(next));
		next.type = PT_SECTION;
		next.cat = (unsigned char)pi.cat;
		next.section = pi.section;
		next.rowOffset = 0;
		next.parentItem = (short)itemIndex;
		PushPageState(next);
		RebuildPage();
		// A12 (ch 83 step 5): slot 0 on page 1 may be the desc row (or a
		// group header) — start the cursor on the first selectable row.
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = FirstSelectableItemIndex();
		if(dbglog_throttle("NativeMenu.page")){
			char crumbs[96];
			crumbs[0] = '\0';
			BuildCrumbs(crumbs, (int)sizeof(crumbs));
			dbglog("[NativeMenu] page open section=%s crumbs=%s",
				g_pageName[0] ? g_pageName : "?", crumbs);
		}
		return true;
	}
	case IK_OPEN_OVERLAY:
		ClearPresetConfirm();
		ClearResetConfirm();
		ClearNamedConfirm();
		if(config) config->debugMenuOpen = 1;
		if(dbglog_throttle("NativeMenu.open_overlay"))
			dbglog("[NativeMenu] open ImGui from native page");
		return true;
	case IK_SAVE:
		__try { PersistConfigAndExtras(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		if(dbglog_throttle("NativeMenu.save"))
			dbglog("[NativeMenu] save INI requested");
		return true;
	case IK_MESSAGE:
	case IK_GROUP:
	case IK_DESC:
		return true; // informational/non-selectable rows: consume accept, no action/write
	case IK_OPEN_PRESETS: {
		if(g_pageStackTop < 0 || g_pageStackTop >= 16) return true; // stack full
		ClearPresetConfirm();
		PageState next;
		memset(&next, 0, sizeof(next));
		next.type = PT_PRESETS;
		{
			int tc = NativeToolsCat();
			next.cat = (unsigned char)(tc < 0 ? 0 : tc);
		}
		next.section = -1;
		next.rowOffset = 0;
		next.parentItem = (short)itemIndex;
		PushPageState(next);
		RebuildPage();
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = 0;
		if(dbglog_throttle("NativeMenu.page")){
			char crumbs[96];
			crumbs[0] = '\0';
			BuildCrumbs(crumbs, (int)sizeof(crumbs));
			dbglog("[NativeMenu] page open name=%s crumbs=%s",
				g_pageName[0] ? g_pageName : "?", crumbs);
		}
		return true;
	}
	case IK_PRESET_ROW: {
		// Press-twice-within-2 s confirm in the list. First Accept only arms;
		// the second Accept inside the window applies (never writes on first).
		if(!config){ ClearPresetConfirm(); return true; } // null config: no write
		int idx = (int)pi.rowIndex;
		int count = NativeBridge_PresetCount();
		if(count < 0 || count > 64) count = 0;
		if(idx < 0 || idx >= count){ ClearPresetConfirm(); return true; }
		char nmBuf[48];
		nmBuf[0] = '\0';
		int haveName = 0;
		__try {
			const char* nm = NativeBridge_PresetName(idx);
			if(nm && nm[0]){
				snprintf(nmBuf, sizeof(nmBuf), "%.44s", nm);
				nmBuf[sizeof(nmBuf) - 1] = '\0';
				haveName = 1;
			}
		} __except(EXCEPTION_EXECUTE_HANDLER) { haveName = 0; }
		if(!haveName){ ClearPresetConfirm(); return true; }
		if(!PresetConfirmArmed(idx)){
			// First accept (or expired window): arm only, timer starts now.
			ClearPresetConfirm();
			s_presetConfirm.armed = 1;
			s_presetConfirm.idx = idx;
			s_presetConfirm.row = itemIndex;
			s_presetConfirm.tick = GetTickCount();
			snprintf(s_presetConfirm.name, sizeof(s_presetConfirm.name), "%s", nmBuf);
			s_presetConfirm.name[sizeof(s_presetConfirm.name) - 1] = '\0';
			return true;
		}
		// Second accept inside the window: re-validate identity (idx + name)
		// before any write, then disarm.
		int nameOk = (s_presetConfirm.name[0] && strcmp(s_presetConfirm.name, nmBuf) == 0) ? 1 : 0;
		ClearPresetConfirm();
		if(!nameOk){
			RebuildPage(); // stale index/name: refuse silently, no write
			if(self) *(int*)((DWORD)self + kOffCurrentItem) = ClampItemIndex(itemIndex);
			return true;
		}
		int applied = 0;
		__try { applied = NativeBridge_PresetApply(idx); } __except(EXCEPTION_EXECUTE_HANDLER) { applied = 0; }
		if(applied){
			// Persist only after a confirmed, successful apply.
			__try { PersistConfigAndExtras(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
			if(dbglog_throttle("NativeMenu.set"))
				dbglog("[NativeMenu] set key=preset value=%s(%d)", nmBuf, idx);
		}
		RebuildPage();
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = ClampItemIndex(itemIndex);
		return true;
	}
	case IK_RESET_ALL: {
		PageState* cur = CurPage();
		if(!cur || cur->type != PT_CATEGORY || (int)cur->cat != NativeToolsCat()){
			ClearResetConfirm();
			return true;
		}
		if(!ResetConfirmArmed((int)RCK_ALL, 0, itemIndex)){
			ArmResetConfirm((int)RCK_ALL, 0, itemIndex, "all");
			return true; // first press only arms; never writes
		}
		ClearResetConfirm();
		int touched = 0, ok = 0;
		__try { ok = NativeBridge_ResetAll(&touched) ? 1 : 0; }
		__except(EXCEPTION_EXECUTE_HANDLER) { ok = 0; touched = 0; }
		// Persist even on a partial walk so the INI matches any rows already reset.
		__try { PersistConfigAndExtras(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		if(touched < 0) touched = 0;
		dbglog("[NativeMenu] reset all changed=%d ok=%d", touched, ok ? 1 : 0);
		RebuildPage();
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = ClampItemIndex(itemIndex);
		return true;
	}
	// --- A6: changed-only page -------------------------------------------
	case IK_OPEN_CHANGED: {
		if(g_pageStackTop < 0 || g_pageStackTop >= 16) return true; // stack full
		ClearPresetConfirm();
		ClearResetConfirm();
		PageState next;
		memset(&next, 0, sizeof(next));
		next.type = PT_CHANGED;
		{
			int tc = NativeToolsCat();
			next.cat = (unsigned char)(tc < 0 ? 0 : tc);
		}
		next.section = -1;
		next.rowOffset = 0;
		next.parentItem = (short)itemIndex;
		PushPageState(next);
		RebuildPage();
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = 0;
		if(dbglog_throttle("NativeMenu.page")){
			char crumbs[96];
			crumbs[0] = '\0';
			BuildCrumbs(crumbs, (int)sizeof(crumbs));
			dbglog("[NativeMenu] page open name=%s crumbs=%s",
				g_pageName[0] ? g_pageName : "?", crumbs);
		}
		return true;
	}
	// --- A13: named custom configs + Reload INI (ch 84) -------------------
	case IK_OPEN_NAMED: {
		if(g_pageStackTop < 0 || g_pageStackTop >= 16) return true; // stack full
		ClearPresetConfirm();
		ClearResetConfirm();
		ClearNamedConfirm();
		PageState next;
		memset(&next, 0, sizeof(next));
		next.type = PT_NAMED;
		{
			int tc = NativeToolsCat();
			next.cat = (unsigned char)(tc < 0 ? 0 : tc);
		}
		next.section = -1;
		next.rowOffset = 0;
		next.parentItem = (short)itemIndex;
		PushPageState(next);
		RebuildPage();
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = 0;
		if(dbglog_throttle("NativeMenu.page")){
			char crumbs[96];
			crumbs[0] = '\0';
			BuildCrumbs(crumbs, (int)sizeof(crumbs));
			dbglog("[NativeMenu] page open name=%s crumbs=%s",
				g_pageName[0] ? g_pageName : "?", crumbs);
		}
		return true;
	}
	case IK_NAMED_ROW: {
		if(itemIndex < 0 || itemIndex >= 12) return true;
		char name[64];
		snprintf(name, sizeof(name), "%.63s", s_namedItemNames[itemIndex]);
		name[sizeof(name) - 1] = '\0';
		int valid = 0;
		__try { valid = NativeBridge_CfgNameIsValid(name) ? 1 : 0; }
		__except(EXCEPTION_EXECUTE_HANDLER) { valid = 0; }
		if(!valid || !name[0]){
			ClearNamedConfirm();
			RebuildPage();
			if(self) *(int*)((DWORD)self + kOffCurrentItem) = ClampItemIndex(itemIndex);
			return true;
		}
		// Re-validate against the refreshed list before arming / loading.
		int count = 0;
		__try { count = NativeBridge_CfgListRefresh(); }
		__except(EXCEPTION_EXECUTE_HANDLER) { count = 0; }
		if(count < 0) count = 0;
		if(count > 32) count = 32;
		int found = 0;
		for(int i = 0; i < count; i++){
			const char* nm = NULL;
			__try { nm = NativeBridge_CfgNameAt(i); }
			__except(EXCEPTION_EXECUTE_HANDLER) { nm = NULL; }
			if(nm && strcmp(nm, name) == 0){ found = 1; break; }
		}
		if(!found){
			ClearNamedConfirm();
			RebuildPage();
			if(self) *(int*)((DWORD)self + kOffCurrentItem) = ClampItemIndex(itemIndex);
			return true;
		}
		snprintf(s_namedSelName, sizeof(s_namedSelName), "%.63s", name);
		s_namedSelName[sizeof(s_namedSelName) - 1] = '\0';
		if(!NamedConfirmArmed((int)NACK_LOAD, itemIndex)){
			ClearPresetConfirm();
			ClearResetConfirm();
			ArmNamedConfirm((int)NACK_LOAD, itemIndex, name);
			return true; // first press only arms; never writes
		}
		int tokenOk = (s_namedConfirm.name[0] && strcmp(s_namedConfirm.name, name) == 0) ? 1 : 0;
		ClearNamedConfirm();
		if(!tokenOk){
			RebuildPage();
			if(self) *(int*)((DWORD)self + kOffCurrentItem) = ClampItemIndex(itemIndex);
			return true;
		}
		int ok = 0;
		__try { ok = NativeBridge_CfgLoadNamed(name) ? 1 : 0; }
		__except(EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
		if(ok)
			__try { PersistConfigAndExtras(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		if(dbglog_throttle("NativeMenu.config_load"))
			dbglog("[NativeMenu] config load name=%s ok=%d", name, ok ? 1 : 0);
		// Refresh the list after load; harmless.
		__try { NativeBridge_CfgListRefresh(); }
		__except(EXCEPTION_EXECUTE_HANDLER) {}
		RebuildPage();
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = ClampItemIndex(itemIndex);
		return true;
	}
	case IK_NAMED_NEW:
		// Text entry policy (ch 84 step 3): no native text field; the
		// overlay owns the ImGui name input / Save button.
		ClearPresetConfirm();
		ClearResetConfirm();
		ClearNamedConfirm();
		if(config) config->debugMenuOpen = 1;
		if(dbglog_throttle("NativeMenu.open_overlay"))
			dbglog("[NativeMenu] open ImGui from native page");
		return true;
	case IK_RELOAD: {
		// ch 84 step 6: Reload INI uses the shared reloadAllInis() path,
		// then rebuilds the open page (no writes in draw, SEH-fenced).
		ClearPresetConfirm();
		ClearResetConfirm();
		ClearNamedConfirm();
		__try { reloadAllInis(); }
		__except(EXCEPTION_EXECUTE_HANDLER) {}
		if(dbglog_throttle("NativeMenu.reload"))
			dbglog("[NativeMenu] reload ok");
		RebuildPage();
		if(self) *(int*)((DWORD)self + kOffCurrentItem) = ClampItemIndex(itemIndex);
		return true;
	}
	case IK_BACK:
		return false; // let vanilla route to SwitchToNewScreen(GO_BACK)
	case IK_SETTING:
	default:
		return false;
	}
}

static bool NativeMenu_HandleProcessMenuOptions(void* self, int pressedLR, unsigned char* cancelPressed, int acceptPressed)
{
	if(!self) return false;
	unsigned char screen = CurrentScreenOf(self);
	int item = CurrentItemOf(self);
	// A14 (ch 85 step 4 / ch 15): cancel is the vanilla output flag for Back
	// (action 2). If a cancel is already pending on entry, never edit/accept
	// underneath it — delegate so vanilla routes the cancel (no double-pop).
	bool pendingCancel = false;
	if(cancelPressed){
		__try { pendingCancel = (*cancelPressed != 0); }
		__except(EXCEPTION_EXECUTE_HANDLER) { pendingCancel = false; }
	}

	if(g_pageActive && screen != (unsigned char)kScreenDisplay){
		// Stale page state on another screen: restore slot 4 before anything else.
		StaleResetPage(self, (int)screen);
	}

	if(g_pageActive && screen == (unsigned char)kScreenDisplay){
		// A15 (ch 86 step 1): rebuild before dispatch when the page token is stale.
		EnsurePageFresh();
		if(g_itemCount <= 0) return false;
		int clamped = ClampItemIndex(item);
		if(clamped != item){
			item = clamped;
			*(int*)((DWORD)self + kOffCurrentItem) = item;
		}
		// A12 (ch 83 step 5): the cursor never rests on a non-selectable
		// heading/desc row (vanilla Up/Down skip action 20; this also covers
		// page open, More push and stale rebuilds). Writes only the cursor.
		if(item >= 0 && item < g_itemCount &&
		   IsNonSelectableItemKind(g_items[item].kind)){
			int first = FirstSelectableItemIndex();
			if(first != item){
				item = first;
				*(int*)((DWORD)self + kOffCurrentItem) = item;
			}
		}
		PageState* curp = CurPage();
		int pType = curp ? (int)curp->type : -1;
		int pSec = curp ? (int)curp->section : -1;
		// A14 (ch 85 step 7): row or page change resets debounce + repeat state.
		if(g_inputLastItem != item || g_inputLastPageType != pType ||
		   g_inputLastPageSection != pSec || g_inputLastStackTop != g_pageStackTop){
			ResetInputState();
			g_inputLastItem = item;
			g_inputLastPageType = pType;
			g_inputLastPageSection = pSec;
			g_inputLastStackTop = g_pageStackTop;
			// V7 (P3): selection moved (or page opened/popped) — input path
			// syncs the bar slide and armed clock (never written in draw).
			StyleClocks_SyncInput(self, item);
		}
		if(pendingCancel){
			// Pending Back/ESC cancel: disarm every press-twice confirm and
			// reset repeat state, then let vanilla route the cancel.
			ResetRepeatState();
			ClearPresetConfirm();
			ClearResetConfirm();
			ClearNamedConfirm();
			return false;
		}
		if(acceptPressed != 0)
			ResetRepeatState(); // accept breaks any L/R repeat run (ch 68)
		PageItem pi = g_items[item];
		// A12 (ch 83 step 6): non-selectable heading/desc rows swallow accept
		// and L/R (never editable, never dispatch a vanilla action).
		if(IsNonSelectableItemKind(pi.kind)){
			ResetRepeatState();
			return true;
		}
		// A4: row change or page change resets/clears the preset confirm.
		PresetConfirmCheckRow(item, curp);
		ResetConfirmCheckRow(item, curp); // A5: same for the reset confirm
		NamedConfirmCheckRow(item, curp); // A13: same for named config confirm
		int dir = ((signed char)pressedLR > 0) ? 1 : -1;

		if(pi.kind == IK_SETTING){
			void* row = ResolvePageRow(pi);
			if(!row){
				// A15 (ch 86 step 2): key mismatch -> draw shows "?", event is
				// consumed and the page is rebuilt from the live registry.
				RebuildPage();
				return true;
			}
			// M2: Accept on a setting row is a single +1 edit (same guards as
			// L/R inline). Hex hotkey rows (keySwitch/keyReload) still open the
			// overlay precise editor; read-only and hard-overridden rows consume
			// and never write. A14: accept wins over LR when both arrive.
			int kind = NativeBridge_RowEditKind(row);
			if(acceptPressed != 0){
				const char* rk = NULL;
				__try { rk = NativeBridge_RowKey(row); }
				__except(EXCEPTION_EXECUTE_HANDLER) { rk = NULL; }
				if(rk && MenuCore_RowIsHexKey(rk)){
					ClearPresetConfirm();
					ClearResetConfirm();
					ClearNamedConfirm();
					if(config) config->debugMenuOpen = 1;
					if(dbglog_throttle("NativeMenu.open_overlay"))
						dbglog("[NativeMenu] open ImGui from native page");
					return true;
				}
				if(kind == MERK_READ_ONLY){
					ResetRepeatState();
					return true; // read-only rows consume, no write
				}
				if(IsRowHardOverridden(row)){
					ResetRepeatState();
					return true; // hard-overridden rows never write
				}
				int editChanged = 0;
				ApplySettingEdit(row, 1, 1, &editChanged);
				if(editChanged) StyleClocks_SyncInput(self, item);
				return true;
			}
			if(kind == MERK_READ_ONLY){
				ResetRepeatState();
				return true; // consume L/R; read-only rows do nothing
			}
			// A9 hard-override guard (ch 80 step 3, closes parity gap 7):
			// consume L/R on hard-overridden rows, never write.
			if(IsRowHardOverridden(row)){
				ResetRepeatState();
				return true;
			}
			if(pressedLR != 0){
				DWORD now = GetTickCount();
				// Vanilla 200 ms L/R debounce (accept is never debounced).
				if((DWORD)(now - g_lastEditTick) < kEditDebounceMs) return true;
				g_lastEditTick = now;
				const char* rkey = NULL;
				__try { rkey = NativeBridge_RowKey(row); }
				__except(EXCEPTION_EXECUTE_HANDLER) { rkey = NULL; }
				bool numeric = (kind == MERK_INT || kind == MERK_FLOAT);
				int mult = 1;
				if(numeric){
					// Repeat tracking: same row/page/dir within the idle window.
					bool same = (g_repeatCount > 0) &&
						g_repeatItem == item &&
						g_repeatPageType == pType &&
						g_repeatPageSection == pSec &&
						g_repeatStackTop == g_pageStackTop &&
						g_repeatDir == dir &&
						(DWORD)(now - g_repeatLastTick) <= kRepeatIdleResetMs &&
						rkey && rkey[0] &&
						strncmp(g_repeatRowKey, rkey, sizeof(g_repeatRowKey) - 1) == 0;
					if(same){
						if(g_repeatCount < kRepeatCountCap) g_repeatCount++;
					} else {
						ResetRepeatState();
						g_repeatCount = 1;
						g_repeatItem = item;
						g_repeatPageType = pType;
						g_repeatPageSection = pSec;
						g_repeatStackTop = g_pageStackTop;
						g_repeatDir = dir;
						if(rkey && rkey[0]){
							snprintf(g_repeatRowKey, sizeof(g_repeatRowKey), "%.44s", rkey);
							g_repeatRowKey[sizeof(g_repeatRowKey) - 1] = '\0';
						}
					}
					g_repeatLastTick = now;
					// A14 (ch 85 step 2): first 6 repeats x1, then x4.
					if(g_repeatCount > kRepeatFastAfter) mult = kRepeatFastMult;
				} else {
					// No acceleration for BOOL/ENUM/MASK/NOISEQ (or nav rows).
					ResetRepeatState();
				}
				int editChanged = 0;
				float effStep = ApplySettingEdit(row, dir, mult, &editChanged);
				// V7 (P3): clock write after a successful L/R value edit only.
				if(editChanged) StyleClocks_SyncInput(self, item);
				// A14 receipt (ch 85 step 8 / ch 93): once on row change, once
				// on first acceleration per row; throttled, bounded, no flood.
				if(numeric && g_repeatCount > 0){
					if(g_repeatCount == 1 && g_repeatReceiptStage == 0){
						g_repeatReceiptStage = 1;
						if(dbglog_throttle("NativeMenu.input_repeat_row"))
							LogInputRepeatReceipt(effStep, g_repeatCount);
					} else if(mult > 1 && g_repeatReceiptStage < 2){
						g_repeatReceiptStage = 2;
						if(dbglog_throttle("NativeMenu.input_repeat_fast"))
							LogInputRepeatReceipt(effStep, g_repeatCount);
					}
				}
				return true;
			}
			return false;
		}

		if(acceptPressed != 0){
			bool handled = HandleAcceptOnItem(self, item, pi);
			// V7 (P3): accept changed an armed confirm / value -> input path
			// clock write (page pushes/pops already wrote via RebuildPage).
			if(handled && Style_AcceptChangesState(pi.kind)){
				int curItem = item;
				__try { curItem = CurrentItemOf(self); }
				__except(EXCEPTION_EXECUTE_HANDLER) { curItem = item; }
				if(curItem < 0) curItem = 0;
				if(curItem > 11) curItem = 11;
				StyleClocks_SyncInput(self, curItem);
			}
			return handled;
		}

		if(pressedLR != 0){
			ResetRepeatState();
			return true; // swallow L/R on nav rows
		}
		return false;
	}

	// ADVANCED screen: open root from our "SkyGFX+" row (vanilla MENU_ACTION_MENU,
	// empty GXT name, target DISPLAY as the fallback host).
	if(screen == (unsigned char)kScreenAdvanced && item == kAdvSkyRowIndex){
		NativeMenuScreen* scr = ScreenAt(kScreenAdvanced);
		if(!SafeReadableSpan((DWORD)scr, sizeof(NativeMenuScreen))) return false;
		bool isOurs = false;
		__try {
			isOurs = IsOurAdvRow(scr->m_aItems[kAdvSkyRowIndex]);
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			NativeMenu_StepReceipt("AdvRow.IsOurAdvRow.seh", (int)screen, item);
			return false;
		}
		if(!isOurs) return false;
		if(acceptPressed != 0){
			NativeMenu_StepReceipt("AdvRow.accept", (int)screen, item);
			OpenNativeRoot(self);
			return true;
		}
		if(pressedLR != 0) return true;
	}
	return false;
}

// ---- hooks ---------------------------------------------------------------
static void __fastcall DrawStandardMenus_Hook(void* self, void* /*edx*/, int drawTitle)
{
	bool wantPage = false;
	__try {
		if(g_pageActive){
			unsigned char scr = self ? *(unsigned char*)((DWORD)self + kOffCurrentScreen) : 0xFF;
			if(scr == (unsigned char)kScreenDisplay){
				wantPage = true;
			} else {
				// Safety: unexpected exit from screen 4.
				StaleResetPage(self, (int)scr);
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return;
	}
	if(wantPage){
		// A16 (ch 87 step 4): snapshot CFont state before our draw and
		// restore it on every exit path (normal return or SEH fault) so the
		// vanilla front-end after our page is unchanged.
		unsigned char snap[kCFontStateSize];
		bool saved = CFontStateSave(snap);
		__try { NativeMenu_DrawPage(self, drawTitle); }
		__except(EXCEPTION_EXECUTE_HANDLER) {}
		if(saved) CFontStateRestore(snap);
		return;
	}
	__try { g_drawStandardMenusOrig(self, drawTitle); }
	__except(EXCEPTION_EXECUTE_HANDLER) { return; }
	// Screen 27 brand row: keep the same CFont snapshot/restore contract.
	{
		unsigned char snap[kCFontStateSize];
		bool saved = CFontStateSave(snap);
		__try { NativeMenu_DrawAdvRow(self); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		if(saved) CFontStateRestore(snap);
	}
}

static void __fastcall ProcessMenuOptions_Hook(void* self, void* /*edx*/, int pressedLR, unsigned char* cancelPressed, int acceptPressed)
{
	// V7 (P3): track the cursor across the vanilla handler so Up/Down/wheel/
	// hover selection moves start the 140 ms bar slide from the input hook
	// (never from draw).
	int itemBefore = -1;
	bool trackSel = false;
	__try {
		if(self && g_pageActive && CurrentScreenOf(self) == (unsigned char)kScreenDisplay){
			itemBefore = CurrentItemOf(self);
			trackSel = true;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		trackSel = false;
	}
	__try {
		if(NativeMenu_HandleProcessMenuOptions(self, pressedLR, cancelPressed, acceptPressed))
			return;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
	__try {
		if(g_processMenuOptionsOrig)
			g_processMenuOptionsOrig(self, pressedLR, cancelPressed, acceptPressed);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
	if(trackSel && g_pageActive){
		__try {
			if(CurrentScreenOf(self) == (unsigned char)kScreenDisplay){
				int itemAfter = CurrentItemOf(self);
				if(itemAfter != itemBefore)
					StyleClocks_SyncInput(self, itemAfter);
			}
		} __except(EXCEPTION_EXECUTE_HANDLER) {
		}
	}
}

static void __fastcall SwitchToNewScreen_Hook(void* self, void* /*edx*/, int screen)
{
	__try {
		if(g_pageActive){
			unsigned char cur = self ? *(unsigned char*)((DWORD)self + kOffCurrentScreen) : 0xFF;
			if(cur == (unsigned char)kScreenDisplay){
				// A15 (ch 86 step 1): rebuild before pop when the page token is stale.
				EnsurePageFresh();
				if(screen == kScreenGoBack){
					short parentItem = 0;
					if(PopPageState(&parentItem)){
						RebuildPage();
						MenuSwitchSideEffects(self);
						if(self){
							*(unsigned char*)((DWORD)self + kOffPrevScreen) = *(unsigned char*)((DWORD)self + kOffCurrentScreen);
							*(unsigned char*)((DWORD)self + kOffCurrentScreen) = (unsigned char)kScreenDisplay;
							int target = ClampItemIndex((int)parentItem);
							*(int*)((DWORD)self + kOffCurrentItem) = target;
						}
						if(dbglog_throttle("NativeMenu.page"))
							dbglog("[NativeMenu] page pop name=%s", g_pageName[0] ? g_pageName : "?");
						return;
					}
					ClosePageToAdvanced(self);
					return;
				}
				// Any other transition: restore slot 4 before the original runs.
				RestoreSlot4Backup(); // restores table + clears active/stack (A15)
				g_pageActive = false;
				ClearPageStack();
			} else {
				// Stale page state on another screen: restore and delegate.
				StaleResetPage(self, (int)cur);
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
	__try {
		if(g_switchToNewScreenOrig)
			g_switchToNewScreenOrig(self, screen);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// ---- installation --------------------------------------------------------
static bool BuildProcessMenuOptionsTrampoline(void)
{
	const DWORD src = kProcessMenuOptionsSite;
	const BYTE expected[5] = { 0x8B, 0x44, 0x24, 0x0C, 0x53 };
	if(!VerifySiteBytes(src, expected, 5, "NativeMenu.ProcessMenuOptions.bytes"))
		return false;
	BYTE* tramp = (BYTE*)VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if(tramp == NULL) return false;
	memcpy(tramp, (const void*)src, 5);
	tramp[5] = 0xE9;
	DWORD jmpBack = (src + 5) - ((DWORD)(uintptr_t)tramp + 5 + 5);
	memcpy(tramp + 6, &jmpBack, 4);
	FlushInstructionCache(GetCurrentProcess(), tramp, 16);
	g_processMenuOptionsOrig = (ProcessMenuOptions_t)tramp;
	return true;
}

static bool BuildSwitchToNewScreenTrampoline(void)
{
	const DWORD src = kSwitchToNewScreenSite;
	const BYTE expected[9] = { 0x56, 0x8B, 0xF1, 0x8A, 0x86, 0x5D, 0x01, 0x00, 0x00 };
	if(!VerifySiteBytes(src, expected, 9, "NativeMenu.SwitchToNewScreen.bytes"))
		return false;
	BYTE* tramp = (BYTE*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if(tramp == NULL) return false;
	memcpy(tramp, (const void*)src, 9);
	tramp[9] = 0xE9;
	DWORD jmpBack = (src + 9) - ((DWORD)(uintptr_t)tramp + 9 + 5);
	memcpy(tramp + 10, &jmpBack, 4);
	FlushInstructionCache(GetCurrentProcess(), tramp, 32);
	g_switchToNewScreenOrig = (SwitchToNewScreen_t)tramp;
	return true;
}

static bool InstallDrawHook(void)
{
	const BYTE expected[5] = { 0xE8, 0x43, 0xDA, 0xFF, 0xFF };
	if(!VerifySiteBytes(kDrawCallSite, expected, 5, "NativeMenu.DrawStandardMenus.bytes"))
		return false;
	if(!SafeReadableSpan(kDrawCallSite, 5))
		return false;
	DWORD target = *(DWORD*)(kDrawCallSite + 1) + kDrawCallSite + 5;
	if(target != kDrawTarget) return false;
	DWORD rel = (DWORD)((uintptr_t)&DrawStandardMenus_Hook) - (kDrawCallSite + 5);
	Patch<DWORD>(kDrawCallSite + 1, rel);
	FlushInstructionCache(GetCurrentProcess(), (void*)kDrawCallSite, 5);
	DWORD patched = *(DWORD*)(kDrawCallSite + 1) + kDrawCallSite + 5;
	return patched == (DWORD)((uintptr_t)&DrawStandardMenus_Hook);
}

static bool InstallProcessMenuOptionsHook(void)
{
	if(!BuildProcessMenuOptionsTrampoline()) return false;
	InjectHook(kProcessMenuOptionsSite, ProcessMenuOptions_Hook, PATCH_JUMP);
	FlushInstructionCache(GetCurrentProcess(), (void*)kProcessMenuOptionsSite, 5);
	return *(const BYTE*)kProcessMenuOptionsSite == 0xE9;
}

static bool InstallSwitchToNewScreenHook(void)
{
	if(!BuildSwitchToNewScreenTrampoline()) return false;
	InjectHook(kSwitchToNewScreenSite, SwitchToNewScreen_Hook, PATCH_JUMP);
	FlushInstructionCache(GetCurrentProcess(), (void*)kSwitchToNewScreenSite, 5);
	return *(const BYTE*)kSwitchToNewScreenSite == 0xE9;
}

static bool AdvancedScreenLooksSane(NativeMenuScreen* scr)
{
	if(!SafeReadableSpan((DWORD)scr, sizeof(NativeMenuScreen))) return false;
	if(memcmp(scr->m_szTitleName, "FEH_DIS", 7) != 0) return false;
	for(int i = 0; i <= 7; i++){
		if(scr->m_aItems[i].m_nActionType == 0) return false;
	}
	for(int i = 8; i < 12; i++){
		if(scr->m_aItems[i].m_nActionType != 0) return false;
	}
	if(scr->m_aItems[7].m_nActionType != (unsigned char)kActBack) return false;
	return true;
}

static void RestoreAdvancedTable(void)
{
	if(!s_advRowInstalled || !s_advBackupValid) return;
	NativeMenuScreen* scr = ScreenAt(kScreenAdvanced);
	if(!SafeReadableSpan((DWORD)scr, sizeof(NativeMenuScreen))) return;
	scr->m_aItems[7] = s_advBackup7;
	scr->m_aItems[8] = s_advBackup8;
	s_advRowInstalled = false;
	InvalidateMenuOptionCache();
}

static bool ApplyAdvancedRowEdit(void)
{
	NativeMenuScreen* scr = ScreenAt(kScreenAdvanced);
	if(!AdvancedScreenLooksSane(scr)) return false;
	s_advBackup7 = scr->m_aItems[7];
	s_advBackup8 = scr->m_aItems[8];
	s_advBackupValid = true;

	// Back moves down one row (same 30px step) so "SkyGFX+" takes the vanilla
	// Back row slot at (320,360) without colliding with FED_ADV at Y=307+.
	NativeMenuItem back = s_advBackup7;
	back.m_X = (unsigned short)kCenterX;
	back.m_Y = 390;
	back.m_nAlign = kAlignCenter;

	NativeMenuItem sky;
	memset(&sky, 0, sizeof(sky));
	sky.m_nActionType = kActMenu;
	sky.m_szName[0] = '\0';
	sky.m_nType = kTypeEnter;
	sky.m_nTargetMenu = (char)kScreenDisplay;
	sky.m_X = (unsigned short)kCenterX;
	sky.m_Y = 360;
	sky.m_nAlign = kAlignCenter;

	scr->m_aItems[8] = back;
	scr->m_aItems[7] = sky;
	s_advRowInstalled = true;
	InvalidateMenuOptionCache();
	return true;
}

} // namespace

void NativeMenu_Install(void)
{
	__try {
		if(InterlockedCompareExchange(&s_installReceiptDone, 1, 0) != 0) return;
		if(dbglog_first("NativeMenu.coreInit"))
			dbglog("[NativeMenu] core init kinds=%d gates=%d step_overrides=%d",
				MENUCORE_KIND_COUNT, MENUCORE_GATE_COUNT, MENUCORE_STEP_OVERRIDE_COUNT);
		if(dbglog_first("NativeMenu.core_adopt"))
			dbglog("[NativeMenu] core adopt edit_kinds=%d steps=%d",
				(int)MERK_COUNT, MENUCORE_STEP_OVERRIDE_COUNT);
		if(!AdvancedScreenLooksSane(ScreenAt(kScreenAdvanced))){
			dbglog("[NativeMenu] stage2b FAILED: advanced table precheck (hooks=0 advRow=0)");
			return;
		}
		bool drawOk = InstallDrawHook();
		bool procOk = false;
		bool switchOk = false;
		if(drawOk) procOk = InstallProcessMenuOptionsHook();
		if(drawOk && procOk) switchOk = InstallSwitchToNewScreenHook();
		bool rowOk = false;
		if(drawOk && procOk && switchOk) rowOk = ApplyAdvancedRowEdit();
		if(drawOk && procOk && switchOk && rowOk){
			dbglog("[NativeMenu] stage2b installed hooks=3 advRow=1 (draw=0x%08X proc=0x%08X switch=0x%08X screen=%d item=%d action=%d) sections=%d",
				(unsigned)kDrawCallSite, (unsigned)kProcessMenuOptionsSite, (unsigned)kSwitchToNewScreenSite,
				kScreenAdvanced, kAdvSkyRowIndex, (int)kActMenu, NativeBridge_SectionCount());
			// A16 (ch 87 step 7): one-shot art-pass receipt. back7 is the
			// vanilla DrawBackground sprite 18 auto-drawn for screens 4/27
			// (our code never writes m_BackgroundSprite); arrow = vanilla
			// sprite 0 gated by m_bMapLoaded/NULL/screens; font_restore =
			// CFont snapshot/restore around our draw; title_glyph =
			// plus_fallback (see kBrandTitle).
			if(dbglog_first("NativeMenu.art_pass"))
				dbglog("[NativeMenu] art pass back7=1 arrow=1 font_restore=1 title_glyph=none");
			// P0 (V1): one-shot Style Spec v1 token/clock scaffolding receipt.
			// Key is collision-free in the 64-slot dbglog_first hash table.
			if(dbglog_first("NativeMenu.style_v1_init"))
				dbglog("[NativeMenu] style init version=1 spec=style-v1 palette=vi-night row_pitch=30 bar_ms=140 page_ms=120 armed_ms=90");
			// P1 (V2): one-shot row/selection layout receipt. Key hashes to
			// dbglog_first slot 0 (verified collision-free against all
			// literal dbglog_first keys in the tree at build time).
			if(dbglog_first("NativeMenu.style_geometry_rows"))
				dbglog("[NativeMenu] style layout pitch=30 slots=12 bar=x36-604 rail=3 spec=style-v1");
			// P2 (V4): one-shot shell chrome receipt (eyebrow / text-only
			// bundle mark / 3-segment crumb strip / footer divider). Key hashes
			// to dbglog_first slot 55 (free against all literal keys in the
			// tree at build time). markers/armed fields are the P2 contract
			// values; the marker copy + armed solid fill land in V5.
			if(dbglog_first("NativeMenu.style_shell_p2"))
				dbglog("[NativeMenu] style chrome eyebrow=1 bundle=1 crumbs=3 markers=locked,restart,gated,modified armed=1");

			// P2 (V5): one-shot marker/armed-state receipt. V9: local one-shot
			// guard (was dbglog_first key NativeMenu.style_state_markers,
			// slot 5 collided with neodrops_device_recreate). Existing
			// chrome/style receipts unchanged.
			if(StyleReceiptFirst(SR_MARKERS))
				dbglog("[NativeMenu] style markers locked=1 restart=1 gated=1 modified=1 ro=1 off=1 error=1 armed=1");
			// P3 (V7): one-shot motion-clocks receipt. V9: local one-shot
			// guard (was dbglog_first key NativeMenu.wiring_motion_clocks_style,
			// slot 59 collided with RaceHooksInstalled/RaceCpUpdateFault/
			// RaceStartSkipNoData). Existing receipts/formats unchanged.
			if(StyleReceiptFirst(SR_MOTION))
				dbglog("[NativeMenu] style motion bar_ms=140 page_ms=120 armed_ms=90 clocks=input,page,rebuild");
			// P3 (V8): one-shot backdrop receipt. Key hashes to dbglog_first
			// slot 13 (free against all literal keys in the tree at build
			// time). Existing receipts/formats unchanged.
			if(dbglog_first("NativeMenu.style_backdrop_landed"))
				dbglog("[NativeMenu] style backdrop bands=24 wash=1 keyline=6 alpha_max=16");
			// M2: one-shot simplified navigation receipt (file-local one-shot
			// table, collision-free; counts from the live MenuNav/registry model).
			if(StyleReceiptFirst(SR_SIMPLIFIED))
				dbglog("[NativeMenu] simplified categories=%d sections=%d tools=7",
					MenuNav_CategoryCount(), NativeBridge_SectionCount());
			// U8 (P2 polish): one-shot token/sanitizer/truncation receipt.
			if(StyleReceiptFirst(SR_POLISH))
				dbglog("[NativeMenu] style polish palette=1 safe_copy=1 marker_split=1 trunc=1");
		}else{
			if(s_advRowInstalled) RestoreAdvancedTable();
			dbglog("[NativeMenu] stage2b FAILED: draw=%d proc=%d switch=%d row=%d",
				drawOk ? 1 : 0, procOk ? 1 : 0, switchOk ? 1 : 0, rowOk ? 1 : 0);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(dbglog_first("NativeMenu.install_seh"))
			dbglog("[NativeMenu] stage2b FAILED: SEH during install");
	}
}
