# GTA VI-bundle look for the native settings menu — Style Spec v1 restyle plan

Status: docs-only plan, reconciled against `docs/reports/gta6-menu-visual-research.md` (Style Spec v1). Lane: doc-writer. Snapshot: 2026-12-25 UTC.
Scope: `docs/plans/gta6-look-menu-rearrangement-plan.md` only; no source, INI, build or resource edits.
Host: current native menu (`src/core/menu_native.cpp`, `menu_native.h`, `menu_native_bridge.cpp`, `menu_core.*`, `menu_sections.cpp`, `menu_settings.cpp`, `menu_rows.cpp`) on the SA v1.0 US ADVANCED screen (27), 12-slot table, slot-4 page swap.
Authority: `docs/reports/gta6-menu-visual-research.md` §GTA VI Style Spec v1 (`:61-237`) is the visual source of truth; this plan implements it and records any earlier disagreement with the research winner.
Evidence: `[V]` = read in live tree; `[D]` = prior report/plan; `[T2]` = static agreement, no runtime screenshot.

## Bundle framing

**Framing premise.** Grand Theft Auto: San Andreas Remastered is positioned as an official companion release in the **GTA VI launch bundle** — a "Legacy Classics within the GTA VI bundle" settings experience. It is not a mod skin. It shares GTA VI's Rockstar design system: night ground, pastel lights, sunset accent ramp, Pricedown display type over a clean UI sans, wide bar selection, short eased motion and first-party copy (`gta6-menu-visual-research.md:10-16`).

**What that means for this plan.**
- The shell is one product family with GTA VI (`gta6-menu-visual-research.md:12-16`). The bundle mark (`VI` / `LAUNCH SERIES`) and official copy live only in the shell; page/row labels stay content-owned and neutral.
- Drawn strings must read as official first-party UI and must **never** mention a mod name or third-party product. Zero `SkyGFX` / `SkyGFX+` / `SKYGFX PLUS` in the draw path; retain the de-brand vocabulary (`docs/reports/native-menu-debrand.md:11-81`).
- Do not add Rockstar/GTA VI logo bitmaps, palm silhouettes or third-party art; the bundle mark is text, not a texture (`gta6-menu-visual-research.md:196,219`).
- Technical host stays SA v1.0 US: slot-4 page swap, hooks `0x57BA58` / `0x576FE0` / `0x573680`, 12-slot screen table, CFont, action contract `102/12` rows, `5/11` nav, `2/11` Back, screen-27 row injection. The research verdict keeps every SA navigation rule and replaces only the **skin** (`gta6-menu-visual-research.md:20,228-237`).

## Rockstar current-stage parity mandate

This menu restyle is the **first visible surface of a broader programme**: bring the whole remaster to parity with Rockstar's current stage — as if all the games in the GTA VI bundle were running together at once, sharing one Rockstar compatibility and design system. The settings shell sets the standard the rest of the remaster is measured against: one shell grammar, one palette, one motion language, one compatibility contract across legacy titles.

Companion documents, being written in parallel (referenced by path; this plan does **not** wait for them and does not depend on their contents):
- `docs/plans/rockstar-parity-master-prompt.md`
- `docs/reports/rockstar-parity-gap-scorecard.md`

This mandate does **not** change any technical constraint, frozen contract or phase/agent ordering in this plan. Menu scope only.

## Style Spec v1 reconciliation (research wins)

The first draft of this plan proposed a larger rearrangement before the research landed. Reconciled
against `docs/reports/gta6-menu-visual-research.md`, the research Style Spec v1 wins every
disagreement below; the superseded proposals are **not** in v1.

| Topic | Earlier plan proposal | Style Spec v1 / research winner | Status in this plan |
|---|---|---|---|
| Page model / tabs | 7 interactive top tabs (`DISPLAY`, `GRAPHICS`, …), `IK_TAB_BAR`, L/R cycling | Keep 8 categories and 29 sections; read-only breadcrumb/tab strip; no L1/R1 binding (`gta6-menu-visual-research.md:36,152,236,403`) | Superseded; 7-tab map listed as deferred future only |
| Row pitch / budget | 34 px pitch, 9 content rows, 8+More | 30 px pitch, 12 slots, `100+30·i`; 10 content + More + Back or 11 content + Back (`:133-143`) | Research wins; current pagination untouched |
| Desc/header budget | Implicit 10-content slots | Desc and group headers consume slots; desc+2 headers+7 settings = 10 content slots; 10 settings+desc+header+More+Back = 14 slots impossible (`:143,321`) | Research wins |
| More / Back placement | Left x=56, Y=424 | More centred X=320 Y=400; Back centred X=320 Y=430 or slot n; no right value (`:137-138`) | Research wins |
| Title / typography | `FONT_GOTHIC` 1.28/1.90, `SETTINGS` kicker | `FONT_PRICEDOWN` 0.95/1.65 page title; eyebrow + bundle mark; root `GRAPHICS`; `FONT_MENU` body (`:106-119,220`) | Research wins |
| Palette | Vice pink `#FF3B8D`, orange `#FF8A3D`, teal `#32D6C8`, plum `#1C0D2E` | `vi-night #0D0C1A`, cream `#FFF9CB`, lavender `#CCC2F5`, pastel pink/peach/aqua/lime/coral, 6-stop sunset ramp (`:67-100`) | Research wins; exact tokens below |
| Selection bar | 32..608, Y−5..Y+25, 4 px tick, pink fill | X=36..604, Y−3..Y+21 (24 high), cream 16% bar + 3 px sunset rail at 36/37/38; solid `#FFF9CB` armed (`:135,147-153`) | Research wins |
| Backdrop | 16 bands, plum alpha 232–246 | `vi-night` fill + 24 bands (`#1F1F38`→`#0D0C1A`→`#0C0D1B`), 6-segment 2 px top keyline, optional sunset wash ≤16% (`:188-200`) | Research wins |
| Motion | Draw-side `StyleAnim` writes; 140/160 ms; 10 px slide | Clocks written only in input hook/page-open/rebuild; 140/120/90 ms ease-out; page-in 4 px slide; no writes in draw (`:155-168`) | Research wins |
| State markers | Keep `[OVR]/[GATED]/[lock]/(restart)` text | Normalise to `[LOCKED]/[RESTART]/[GATED]/[MODIFIED]/[RO]/[OFF]/[ERROR]` with specified colours; map colours if copy freeze (`:170-186`) | Research wins; mapping below |
| Icons / font | P4 16×16 icon atlas / custom font | v1 zero per-row icons; v1.5 optional 10×10 rect pictograms; Tier B atlas/custom UI font deferred (`:202-212,407-430`) | Research wins; deferred list |

## Design pillars (5)

1. **One Rockstar shell.** Night ground (`#0D0C1A`) with pastel lights; Pricedown for page title/bundle mark; `FONT_MENU` for every settings row/value/control; official first-party copy with zero mod branding.
2. **Sunset accent, disciplined.** The six-stop sunset ramp is for keylines, the 3 px rail, active-tab underlines and large shapes only; never body text, row values or status markers (`gta6-menu-visual-research.md:89-100`).
3. **Flat precision, vanilla grid.** Square bars and 1 px lavender hairlines from `DrawRect`; keep the 30 px pitch, X=57/600 columns, 12 slots, centered More/Back and 26 px hover band (`:125-143`).
4. **Motion with intent.** 90–140 ms ease-out; clocks written in input/page-open/rebuild paths, read-only draw; snap on page change/rebuild/reduced motion; input never gates on animation (`:155-168`).
5. **Truthful state, readable always.** High-contrast cream/lavender text; selection via bar + 3 px rail + text; state via uppercase bracket markers with colour, never colour-only (`:170-186`).

## 1. Information architecture — v1 keeps the SA page model

Style Spec v1 explicitly keeps the 8 categories and read-only tab/breadcrumb strip
(`gta6-menu-visual-research.md:36,152,236,403`). v1 therefore **does not** change `kCats`,
`BuildRootItems`, `s_menuSections`, pagination, Back/More placement, or input.

- Root remains `Graphics`/`GRAPHICS` title + 8 category rows (`Main`, `General`,
  `Post-processing`, `Water & World`, `Vehicle & Peds`, `Lighting & Shadows`, `Advanced`,
  `System`) + `Back` (`src/core/menu_native.cpp:814-834`, `2353-2360`).
- All 29 sections / 361 rows / 316 keys stay in their current order; no section merges, splits
  or id/label renames (`src/core/menu_sections.cpp:79-182`).
- **Read-only breadcrumb/tab strip** sits under the page title at X=40, Y=62: up to 3 segments
  (`GRAPHICS / WATER & WORLD / WATER`), `/` separator muted, active segment cream + 2 px sunset
  underline at Y=74, inactive secondary lavender; truncate earlier segments with `...` rather
  than wrapping; hide on overflow (`gta6-menu-visual-research.md:111,133,347,419`). It is not an
  input target; L1/R1 do nothing; navigation stays Up/Down/Accept/Back rows.
- Tools/System hub, Presets, Custom configs, Reset all settings, Modified settings, System info,
  System status, Search settings, Save settings, Reload settings, Advanced editor, row-options,
  reset confirm, info/diag and press-twice confirms remain unchanged (`:236`, `menu_native.cpp:2362-2381`).
- **Deferred future 7-tab proposal (not v1):** `DISPLAY` (Main, SMAA, SSAO, DOF, Bloom, Motion
  blur, Tonemap, Film grain, Colour filter); `GRAPHICS` (God rays, Sun shafts, Height fog,
  Radiosity, Pipe chain, VCS trails, GTA IV); `LIGHTING` (Lighting, Lighting & Sky, Shadows);
  `WORLD` (Water, Clouds, Buildings, Vegetation); `VEHICLES` (Vehicle); `CHARACTERS` (Peds, SSS);
  `SYSTEM` (General, Advanced, Shields, System tools). Interactive L1/R1 tabs are Tier B, 3+ days
  and out of scope v1 (`gta6-menu-visual-research.md:430`).
- **C++ edits (v1):** `menu_native.cpp` only (tokens, title/row/tab draw, bar/rail, backdrop,
  motion clocks, state markers, optional footer note); `menu_sections.cpp` untouched except
  optional shared wording if approved; `menu_native_bridge.cpp`, `menu_core.*`, `menu_native.h`,
  `build/skygfx.vcxproj` unchanged. No new page type, item kind or action id.

### 1.1 Shell copy and titles (research §9)

| Where | Drawn copy | Notes |
|---|---|---|
| Top-left eyebrow | `GRAND THEFT AUTO · SAN ANDREAS REMASTERED` | `FONT_MENU 0.36/0.55`, uppercase, secondary lavender |
| Top-right bundle mark | `VI` + tiny `LAUNCH SERIES` | `FONT_PRICEDOWN 0.70/1.10` pink + `FONT_MENU 0.30/0.45`; right edge X=604, Y=18; optional text-only |
| Root title | `GRAPHICS` | Keep word; switch to Pricedown; uppercase at format boundary if needed; registry labels unchanged |
| Screen-27 row | `ADVANCED SETTINGS` | Keep current constant (`menu_native.cpp:54`); native arrow remains |
| Page title | Registry category/section label | e.g. `Post-processing`, `Water`, `SSAO`; max width 480 px; no wrap |
| Footer | Vanilla GXT helper + optional left note | No custom helper replacement; `DisplayHelperText(self,NULL)` stays last |

## 2. Visual spec mapping (Style Spec v1 exact)

### 2.1 Palette tokens

Core tokens (alpha over panel/backdrop; solid fallback where given) — research
`gta6-menu-visual-research.md:67-87`:

| Token | Value | Role |
|---|---|---|
| `vi-night` | `#0D0C1A` | Primary background, scrim, text on solid bars |
| `vi-dusk-top` / `vi-dusk-bottom` | `#1F1F38` / `#0C0D1B` | Full-frame dusk gradient |
| `vi-panel` | `rgba(20,19,38,0.88)` (solid `#141326`) | Translucent content panel |
| `vi-panel-border` | `rgba(204,194,245,0.22)` | 1 px panel edge / strong hairline |
| `vi-divider` | `rgba(204,194,245,0.14)` | 1 px row/group/footer dividers |
| `vi-selected-bar` | `rgba(255,249,203,0.16)` | Normal selected-row fill |
| `vi-selected-solid` | `#FFF9CB` | Armed / confirm row fill |
| `vi-rail` | `#FFB2C6 → #FF8C70 → #FF914D` | 3 px left rail on selected/armed rows, three 1 px bands |
| `vi-text-title` | `#FFF9CB` | Page title, selected label/value, headings |
| `vi-text-body` | `#CCC2F5` | Normal row label/value |
| `vi-text-secondary` | `rgba(204,194,245,0.72)` (≈ `#9C95BE`) | Eyebrow, tab strip, group headers, description, footer |
| `vi-text-disabled` | `rgba(204,194,245,0.34)` (≈ `#55516E`) | Read-only/disabled values and messages |
| `vi-text-on-solid` | `#0D0C1A` | Text on `vi-selected-solid` |
| `vi-pink` | `#FFB2C6` | `[LOCKED]`, bundle `VI`, focus accent |
| `vi-peach` | `#FFD4A8` | `[RESTART]`, warnings, section-OFF note |
| `vi-aqua` | `#B8F0EA` | `[GATED]`, informational status |
| `vi-lime` | `#E6FFA3` | `[MODIFIED]`, saved/success |
| `vi-coral` | `#FF8C70` | Error / destructive action text |
| `vi-focus-ring` | `rgba(255,249,203,0.55)` | Optional 1 px focus outline; never instead of bar |

Sunset ramp (keylines, rail, active-tab underline, large shapes only; never body text, values or
state markers; do not mix with the alternate logo ramp) — research `:89-100`:

| Stop | Hex | Use |
|---|---|---|
| Dusk | `#4C5FCA` | Ramp start; 2 px top keyline segment 1 |
| Orchid | `#813DBB` | Keyline segment 2 |
| Flamingo | `#CC46A0` | Keyline segment 3 / large accent |
| Coral | `#F76685` | Keyline segment 4; active-tab underline centre |
| Tangerine | `#FF885F` | Keyline segment 5 / rail highlight |
| Amber | `#FFA948` | Keyline segment 6; dark-text accent only |

### 2.2 Typography

CFont has four fixed faces; no native tracking (`gta6-menu-visual-research.md:104-121`). Scale
values are base 640×448 units; `GetHeight() = 18 × scaleY`, stretched at runtime.

| Role | Face | Scale X / Y | Base height | Colour | Edge / drop | Notes |
|---|---|---|---|---|---|---|
| Brand eyebrow | `FONT_MENU` | `0.36 / 0.55` | ≈10 px | `vi-text-secondary` | 0 | Uppercase `GRAND THEFT AUTO · SAN ANDREAS REMASTERED`; optional +1.2 px per-glyph tracking |
| Bundle mark | `FONT_PRICEDOWN` | `0.70 / 1.10` | ≈20 px | `vi-pink` | 1 + drop `vi-night` | Right X=604, Y=18 `VI`; tiny `LAUNCH SERIES` beneath `FONT_MENU 0.30/0.45` |
| Page title | `FONT_PRICEDOWN` | `0.95 / 1.65` | ≈30 px | `vi-text-title` | 1 + drop `vi-night` | Left X=40, Y=26; one line; max width 480 px; no wrap |
| Tab / breadcrumb | `FONT_MENU` | `0.42 / 0.62` | ≈11 px | active `vi-text-title`; inactive `vi-text-secondary`; `/` muted | 0 | X=40, Y=62; active underline 2 px at Y=74 (3 sunset segments); read-only |
| Group header | `FONT_MENU` | `0.52 / 0.80` | ≈14 px | `vi-text-secondary` | 0 | Uppercase; X=57 at row Y; optional 1 px divider; consumes a slot |
| Section description | `FONT_SUBTITLES` | `0.46 / 0.85` | ≈15 px | `vi-text-secondary` | 0 | X=57; single line, ellipsis at 520 px; consumes a slot; sentence case |
| Row label | `FONT_MENU` | `0.70 / 1.00` | 18 px | selected `vi-text-title`; normal `vi-text-body`; non-selectable `vi-text-secondary`; disabled `vi-text-disabled` | 0 (fallback 1 + drop `vi-night`) | X=57, Y=`100+30·i`; keeps 26 px hover band and 30 px pitch |
| Row value | `FONT_MENU` | `0.70 / 1.00` | 18 px | inherits row; disabled `vi-text-disabled`; markers use accent | 0 (fallback 1) | Right X=600, same Y; no value on centred More/Back |
| State marker | `FONT_MENU` | `0.50 / 0.75` | ≈13.5 px | pink / peach / aqua / lime / secondary | 0 | Uppercase brackets `[LOCKED]`, `[RESTART]`, `[GATED]`, `[RO]`, `[MODIFIED]`; stays inside 520 px label budget |
| Confirm / armed | `FONT_MENU` | `0.70 / 1.00` | 18 px | `vi-text-on-solid` | 0 | On `vi-selected-solid`; `[press again]` suffix; no blink |
| Footer left note | `FONT_MENU` | `0.40 / 0.60` | ≈11 px | `vi-text-secondary` | 0 | X=40, bottom `H−10`; ends before X=520, and before X=260 (≤24 chars) when Back is at Y=430; optional |
| Footer helper | vanilla `DisplayHelperText` | `0.40 / 0.60` | ≈11 px | vanilla white + alpha fade | 0 | Right X=610, bottom `H−10`; never replaced |

**Tracking rule:** CFont has no letter-spacing. Use uppercase + word spacing for eyebrow/tab
strip; optional per-glyph 1.2 px advance for eyebrow/bundle label only; never pad row labels,
values, `More >` or `Back` with spaces (`:121`).

**Font verdict:** keep Pricedown for page titles/bundle mark and `FONT_MENU` for all settings
content; no custom UI font in v1. A Latin custom bitmap **display** font (eyebrow/bundle/title
only) is Tier A, 3–4 days, only if Pricedown reads too "SA" (`:424`); a full custom UI font /
localized atlas is Tier B, 5+ days, deferred (`:427`).

### 2.3 Layout geometry and 12-slot budget

Base 640×448, scaled by `StretchX/Y`; deliberately close to vanilla so hover/input stay calibrated
(`gta6-menu-visual-research.md:125-143`):

| Element | X | Y | Notes |
|---|---|---|---|
| Top keyline | 0..640 | 0 | 2 px tall, 6 sunset segments; 6 `DrawRect` calls |
| Brand eyebrow | 40 | 14 | Height ≈10 px; ends before bundle mark |
| Bundle mark | right 604 | 18 | `VI` + `LAUNCH SERIES`; optional |
| Page title | 40 | 26 | Height ≈30 px, ends ≈56; max width 480 px; no wrap |
| Tab / breadcrumb strip | 40 | 62 | Active underline at Y=74, 2 px; ends ≈76 |
| Row grid | label 57; value right 600 | `100 + 30·i`, i=0..11 | 12 slots, Y=100..430; glyph box 18 px; hover band `[Y,Y+26]` |
| Selection bar | 36..604 (width 568) | `Y−3`..`Y+21` (height 24) | Square corners; 3 px rail at X=36..38; 6 px gap to next row |
| Group header / desc | 57 | normal row Y | Slot-consuming; no bar, value or arrow |
| More row | centred 320 | 400 | Only when >11 entries remain; no value |
| Back row | centred 320 | 430 (or slot n) | Vanilla placement; no value; same selected bar when focused |
| Footer divider | 40..604 | 424 | 1 px `vi-divider` |
| Footer band | 40..610 | 424..448 | Left note optional; right helper `DisplayHelperText`; left note < X=260 (≤24 chars) when Back at Y=430, else < X=520 |
| Safe margin | 24 left / 24 right | 12 top / 0 bottom | Bars 36..604 leave 12 px inside 24 px margin; title starts 40 |

**12-slot hard edge (research wins).** Content rows are 10 when `More >` is present, plus More +
Back = 12; on the final page with no More, up to 11 content + Back = 12. Group headers and
section descriptions are content rows in the current builder (`menu_native.cpp:2538-2628`):
- a page with a description and a group header has **8 setting rows + desc + header + More +
  Back = 12**, not 10 setting rows;
- with two group headers it is **7 setting rows + desc + 2 headers + More + Back = 12** (10
  content slots including desc + 2 headers + 7 settings);
- a literal 10 setting rows + desc + header + More + Back is **14 slots → impossible** without
  changing the engine table.
Keep 30 px pitch, 12 slots, Y=100..430, X=57/600; do not re-space to 28/32/34 px
(`gta6-menu-visual-research.md:143,321,398-399`).

### 2.4 Selection style (research §4)

- **One bar, no arrow on page rows.** Retire `DrawSelectionArrow` on page rows; keep sprite-0
  arrow only on screen-27 entry row (`gta6-menu-visual-research.md:147`; `menu_native.cpp:2918-2952,3231-3241`).
- **Normal selected row:** `vi-selected-bar` at X=36..604, Y−3..Y+21 (24 high) + 3 px rail at
  X=36, 37, 38 using `#FFB2C6`, `#FF8C70`, `#FF914D` + `vi-text-title` label and value; label
  stays X=57 (21 px bar padding before text); square corners, no pill (`:135,148`).
- **Armed / confirm row:** solid `vi-selected-solid #FFF9CB` bar + `vi-text-on-solid #0D0C1A`
  label/value + `[press again]` suffix; 2 s existing window; no blink; expiry snaps (`:149`).
- **Centred More/Back:** same wide bar when focused; only text alignment is centered; no narrow
  bar, no right value (`:150`).
- **Non-selectable rows:** group header/desc/message get no bar/rail; group/desc secondary
  lavender, messages disabled lavender (`:151`).
- **Read-only info rows:** no filled highlight; muted text + right value only; action rows use
  normal bar (`:153`).
- **Tabs:** read-only breadcrumb strip; not pill-shaped, not focusable; active segment cream +
  2 px sunset underline; inactive secondary; no L1/R1 (`:152,403`).

### 2.5 Backdrop treatment (research §7)

V1 recipe, no new asset (`gta6-menu-visual-research.md:188-200`):
1. Full-frame `vi-night #0D0C1A` fill at `{0,0,w,h}` after `DrawBackground` has drawn black +
   back7; visually replaces the black frame/back7 panel without changing `m_BackgroundSprite`
   and without drawing sprite 13–19 or writing `0xBA8298`.
2. **24 horizontal bands** from `vi-dusk-top #1F1F38` at top through `vi-night #0D0C1A` around
   55% to `vi-dusk-bottom #0C0D1B` at bottom; 24 `DrawRect` calls; 12 bands is the floor.
3. Optional sunset wash at bottom-right: 12 vertical bands inside X=360..640, Y=260..448 using
   Coral/Tangerine/Amber at 0–16% alpha (max 16%); never behind row text above 16%; keep the
   night ground dominant.
4. **2 px top keyline:** six `DrawRect` segments across X=0..640 using the sunset ramp.
5. Optional tiny `VI` bundle mark at top-right as text, not texture; no palm silhouette, no logo
   bitmap, no noise grain in v1.
6. **Deferred:** blurred glass snapshot/live scene needs an earlier hook/backbuffer copy + blur +
   state/device-loss handling (Tier B, 5+ days); do not promise in v1.

### 2.6 Motion rules and clocks (research §5)

Easing: `t = clamp((now−start)/dur, 0, 1); eased = 1 − (1−t)³`; wrap-safe unsigned `GetTickCount`
subtraction. **Clocks are written only in the input hook / page-open / rebuild paths; draw is
read-only; no heap; no writes in draw** (`gta6-menu-visual-research.md:155-168`). Implement as
POD static clocks in `menu_native.cpp`: `g_styleSelStart`, `g_stylePageStart`, `g_styleArmedStart`
plus previous row Y / page serial; writers `StyleClocks_OnPageOpen/Rebuild()` (from
`OpenNativeRoot`/`RebuildPage`) and `StyleClocks_OnInput(self)` (in
`NativeMenu_HandleProcessMenuOptions`/`HandleAcceptOnItem` when the item or arm state changes);
draw only reads `GetTickCount` + starts. If a navigation path bypasses the process hook, the bar
snaps to the new Y (safe fallback).

| Event | Duration | Behaviour |
|---|---|---|
| Selection bar / active-tab underline move | 140 ms | Interpolate Y from previous row to new row; snap if jump >3 rows, page changed or rebuilt; text colour switches same frame (no ghosted crossfade) |
| Page-in (title/rows) | 120 ms | Fade content alpha 0→255 and slide up 4 base px; input live immediately; no page-out, Back cuts |
| Armed / confirm fill | 90 ms | Fade bar `vi-selected-bar` → `vi-selected-solid`; text flips to night; expiry snaps |
| Value / enum change | 0 ms | Snap; no count-up/ticker |
| Warning / state marker | 0 ms | Static; no pulse/blink/bounce |
| Reduced motion / clock unavailable | 0 ms | Snap instantly; no new user setting; optional by construction |

Never use spring/bounce, continuous pulse, looping shimmer, parallax, or slides longer than
4 px (`:168`).

### 2.7 State styling and marker mapping (research §6)

| State | Bar / background | Label | Value | Marker / extra |
|---|---|---|---|---|
| Selected | `vi-selected-bar` + 3 px rail | `vi-text-title` | `vi-text-title` | Bar; no arrow on page rows |
| Armed / confirm | `vi-selected-solid` | `vi-text-on-solid` | `vi-text-on-solid` | `[press again]`; 2 s; no blink |
| Normal | none | `vi-text-body` | `vi-text-body` | — |
| Disabled / non-selectable | none | secondary (header/desc) or disabled (message) | none / disabled | No bar/arrow; group uppercase, desc sentence case |
| Read-only | normal bar if focused | selected/normal | `vi-text-disabled` | `[RO]` muted lavender; may still be selected for info/options |
| `[LOCKED]` | none (not editable); normal bar only if selectable for info | normal | effective value `vi-text-disabled` | `[LOCKED]` in `vi-pink #FFB2C6`; reason on row-options/footer |
| `[RESTART]` | normal bar when selected | normal/selected | normal | `[RESTART]` in `vi-peach #FFD4A8`; page notice desc/footer |
| `[GATED]` | normal bar when selected | normal | value `vi-text-disabled` | `[GATED]` in `vi-aqua #B8F0EA`; row stays editable |
| `[MODIFIED]` | normal bar when selected | normal | normal | `[MODIFIED]` in `vi-lime #E6FFA3` or 3 px lime dot after label; optional |
| Section OFF | title suffix `(OFF)` | title normal | values dimmed | `[OFF]` note in `vi-peach` in desc/footer; rows selectable/editable |
| Error | none | `vi-coral #FF8C70` message | — | `[ERROR]` only where a message is drawn; vanilla error sound unchanged |

**Copy mapping from existing draw path** (`menu_native.cpp:3134-3192`): `[OVR]` hard override and
`[lock]` water/reflection overrides → `[LOCKED]` (`vi-pink`); `(restart)` label suffix →
`[RESTART]` (`vi-peach`); `[GATED]` stays (`vi-aqua`); `[RO]` stays (muted lavender); add
`[MODIFIED]` (`vi-lime`) where the changed state is shown; section `(OFF)` title + `[OFF]` peach
note; error messages `[ERROR]` coral. If a copy freeze forbids renaming, map token colours to the
existing strings and keep semantics identical; never colour-only (`:186`). Row-flag receipts
(`[NativeMenu] row flags key=... ro=... ovr=... gate=... restart=...`) stay unchanged.

### 2.8 Icons and deferred-costly list (research §8, feasibility ranking)

- **v1 icons:** zero per-row icons. Hierarchy comes from the 3 px rail, wide bar, uppercase
  group headers, 1 px dividers, tab underline and state markers; `More >`/`Back` are text.
  Never repurpose the arrow sprite or draw ASCII fake icons (`gta6-menu-visual-research.md:202-212`).
- **v1.5 optional (Tier A, medium):** six 10×10 base-px pixel-grid pictograms (sun / ripple /
  car / lamp / shield / gear), each 1–6 axis-aligned `DrawRect`s, 2 px cells, root hub/category
  headers only; labels shift to X=68 when icon occupies 44..54; art-review first (`:209,423`).
- **Deferred / costly (Tier B — not v1):**
  - Rounded pill rows/tabs via 9-slice texture: Tier B, 3+ days.
  - Per-row icon atlas (32×32, 6–8 glyphs): Tier B, 3+ days; use v1.5 rect-glyph fallback.
  - Full custom UI font / localized atlas: Tier B, 5+ days; v1 uses Pricedown + `FONT_MENU`.
  - Gradient title fill (sunset inside letters): Tier B, 3+ days; solid cream + keyline safer.
  - Blurred glass snapshot / live scene behind menu: Tier B, 5+ days; needs earlier hook/backbuffer.
  - Interactive L1/R1 tab row: Tier B, 3+ days; changes input paradigm and conflicts with L/R stepping.
  - (Tier A, optional only) Latin custom bitmap display font for eyebrow/bundle/title: 3–4 days;
    only if Pricedown reads too "SA"; not needed for v1 (`:424-430`).

## 3. Implementation plan (phases P0–P5)

**Global single-writer rules.** `menu_native.cpp` has one writer at a time; serialised order
V1 → V2 → V4 → V5 → V7 → V8 (P4 and optional V10 only after user decision). `menu_native.h`,
`menu_native_bridge.cpp`, `menu_core.*`, `menu_sections.cpp`, `build/skygfx.vcxproj` are frozen
unless a phase names them; never parallel with `menu_native.cpp`. Before P0 archive the
untracked menu family + `skygfx.ini`; record `git rev-parse HEAD`, archive path and ASI
bytes/mtime/sha256 at every phase exit (`docs/reports/native-menu-execution-report.md:322-332`).
Do not edit `presetConfigs[]`, `presetNames[]`, `kKeyDefaults`, registry rows/keys/defaults,
`kCats`, `s_menuSections`, pagination or the ImGui overlay.

**Frozen contracts in every phase.** Hook sites `0x57BA58`, `0x576FE0`, `0x573680` and install
order/prechecks (`menu_native.cpp:4477-4638,4699-4738`); `NativeMenuScreen` 0xE2 / 12-slot table
(`:121-140`); slot-4 backup/restore fail-closed (`:670-700,3282-3387`); action contract
`102/12` rows, `5/11` nav, `2/11` Back, `20` skip (`:63-72`); screen-27 row 7/8 injection
(`:4665-4694`); page stack depth 16; `IniPathForSlot` + `saveConfigTo` +
`MenuWriteMissingIniKeys` persistence; `legacyFaithful`/default behaviour; 8 categories, 29
sections, 361 rows/316 keys; pagination 10/11 and centered More/Back; receipts tags/formats
except documented new `[NativeMenu] style` lines; no mod name in drawn strings; no writes to
`m_BackgroundSprite`/`m_aFrontEndSprites`; CFont snapshot/restore around draw.

**P0 — tokens + helpers + clock scaffolding (V1).** Files: `menu_native.cpp` only. Add Style Spec
v1 palette/type/geometry constants, `Style_DrawRect` wrapper for `0x727B60`, pure ease/measure
helpers, `StyleClocks` POD statics + writer/reader helpers, no visible change; one-shot receipt
`[NativeMenu] style init version=1 spec=style-v1 palette=vi-night row_pitch=30 bar_ms=140
page_ms=120 armed_ms=90`. Hardening: rect clamp `[-8..w+8]/[-8..h+8]`, SEH around DrawRect, no
heap, no Config/INI writes; draw never writes clocks. Tests: `python tools/fast_build.py --fastest`,
deploy, ASI stat, existing receipts unchanged. Rollback P0 backup archive.

**P1 — rows, type, selection bar, state base (V2; wave check V3).** Files: `menu_native.cpp`
only. Apply exact palette/typography, Pricedown page title, 30 px grid unchanged, X=57/600,
wide cream bar + 3 px rail (square, no pill), retire page arrow, keep screen-27 arrow, 1 px
`vi-divider` hairlines (row/group/footer at Y=424), normal/disabled/RO states, group/desc
slot-consuming style. Frozen: pagination, 12-slot budget, action ids, page model, screen-27
arrow. New receipt: `[NativeMenu] style layout pitch=30 slots=12 bar=x36-604 rail=3
spec=style-v1` one-shot. Hardening: bar within 24 px height, text edge fallback configurable,
label/value truncation at 520/600, no value on centered rows; no clipped 430 row. Tests: all
29 sections pages, desc+header budget (7 settings + desc + 2 headers max), screenshot sample,
no mod-name strings; rollback P1 backup.

**P2 — shell chrome, copy, markers, armed confirm, footer (V4, V5 serialised; wave check V6).**
Files: `menu_native.cpp` only; optional `menu_sections.cpp` shared wording only if approved
(`:152-154` remove stale "instancing"; `:156` `Forward+` -> `Forward Plus`). Add eyebrow
`GRAND THEFT AUTO · SAN ANDREAS REMASTERED`, optional text `VI`/`LAUNCH SERIES`, root title
`GRAPHICS` (format-boundary uppercase only), read-only 3-segment breadcrumb strip at (40,62)
with 2 px sunset underline at Y=74, footer divider at 424, optional
left note with X<260 cap when Back at 430, state markers `[LOCKED]/[RESTART]/[GATED]/[MODIFIED]/
[RO]/[OFF]/[ERROR]`, armed solid `vi-selected-solid` + `[press again]`, no blink. Frozen:
navigation/input; no L1/R1; no `IK_TAB_BAR`; registry labels unchanged; no 7-tab apply. New
receipts: `[NativeMenu] style chrome eyebrow=1 bundle=1 crumbs=3 markers=locked,restart,gated,modified
armed=1` one-shot; `style fallback reason=<measure|draw>` failure-only. Hardening: crumb
truncation, title max 480 px, marker strings fit 520 budget, copy never mentions a mod; SEH;
no draw writes. Tests: root/category/section/row-options/preset-confirm screens; armed state
snapshot; all markers; 8 categories intact; rollback P2 backup.

**P3 — backdrop and motion clocks (V7, V8 serialised; wave check V9).** Files:
`menu_native.cpp` only. Backdrop: full `vi-night` fill + 24 bands `#1F1F38→#0D0C1A→#0C0D1B`,
optional bottom-right 12-band sunset wash ≤16% alpha, top keyline; never draw sprite 13–19 or
write `0xBA8298`. Motion: clocks written in input/open/rebuild only; 140 ms selection/underline,
120 ms page-in fade + 4 px slide, 90 ms armed fill; snap on >3 rows/page change/rebuild/reduced
motion; no writes in draw; no ghost crossfade. Frozen: input timing, confirm 2 s, hook
contract, no texture/new hook. New receipts: `[NativeMenu] style motion bar_ms=140 page_ms=120
armed_ms=90 clocks=input,page,rebuild` one-shot; `style backdrop bands=24 wash=1 keyline=6
alpha_max=16` one-shot; `style fallback reason=<rect|clock>` failure-only throttled. Hardening:
wrap-safe unsigned subtraction, `dt=0` snap, no per-frame alloc, DrawRect SEH, clocks POD static,
no Config/INI/render-state writes, draw read-only. Tests: static audit no clock writes in draw,
receipt no-flood, CFont restore, 640×448 + 1920×1080 perf, alt-tab; rollback P3 backup to P2.

**P4 — optional v1.5 icons / custom display font only (V10; decision-gated).** Default: not
executed; manifest records "deferred". If approved: v1.5 six rect pictograms in `menu_native.cpp`
(root hub only, labels X=68) or Latin custom display font via new TU/resource + `vcxproj` single
writer; no Tier B items (rounded 9-slice pills, per-row 32×32 icon atlas, full custom UI font,
gradient title fill, blurred live scene, interactive L1/R1 tabs) in v1. Fallback to CFont/rect
icons on failure; release texture on device loss/uninstall if font path approved. Tests lock
build green, fallback, alt-tab; rollback revert TU/resource/vcxproj and rebuild.

**P5 — acceptance and leaves (V11, V12).** Docs-only. Build/deploy gate, `skygfx.ini` backup,
run §4 checklist, capture screenshots, grep receipts, record ASI bytes/mtime/sha256, update
`native-menu-art-direction.md` v2 addendum, execution report, `MASTER-TODO.md`, `next-lanes.md`,
rollback archive. No agent signs a runtime screenshot; user/orchestrator owns the final visual
verdict.

## 4. Agent assignments (V1–V12)

| Agent | Phase | Scope / write token | Depends on | Deliverable |
|---|---|---|---|---|
| V1 | P0 | `menu_native.cpp` sole writer | archive baseline | tokens, DrawRect wrapper, clock scaffolding, `style init` |
| V2 | P1 | `menu_native.cpp` sole writer | V1 | rows/type/bar/rail/divider/state base; `style layout` |
| V3 | P1 wave check | docs/report only | V2 | page budget/12-slot/truncation/arrow audit, build log |
| V4 | P2 | `menu_native.cpp` sole writer | V2 | eyebrow/bundle/title/breadcrumb/footer divider |
| V5 | P2 | `menu_native.cpp` sole writer | V4 | markers, armed solid confirm, footer left note, copy audit |
| V6 | P2 wave check | docs/report only | V5 | chrome/crumb/marker/armed/copy/no-mod-name audit |
| V7 | P3 | `menu_native.cpp` sole writer | V5 | input/open/rebuild clocks + 140/120/90 ms draw easing |
| V8 | P3 | `menu_native.cpp` sole writer | V7 | vi-night fill + 24 bands + optional wash + top keyline |
| V9 | P3 wave check | docs/report only | V8 | no-writes-in-draw/clock wrap/CFont restore/no-flood audit |
| V10 | P4 optional | `menu_native.cpp` or new TU/resource + `vcxproj` only if approved | user decision | v1.5 rect icons or custom display font; or documented deferral |
| V11 | P5 acceptance | docs/report + test harness | V8, V9 | screenshots checklist, receipt grep, ASI deploy log |
| V12 | P5 closeout | docs only | V11 | execution report, MASTER-TODO/next-lanes fold, rollback archive |

## 5. Acceptance, risks and mitigations

### 5.1 "Looks like GTA VI" — objective checklist

1. **Palette:** `vi-night #0D0C1A` ground; cream `#FFF9CB` title/selected; lavender `#CCC2F5`
   body; 6-stop sunset ramp only in top keyline, active-tab underline and 3 px rail; pastel
   state markers (`#FFB2C6`, `#FFD4A8`, `#B8F0EA`, `#E6FFA3`, `#FF8C70`); no sunset ramp in body
   text/values/markers.
2. **Geometry:** 30 px pitch, Y=100..430, X=57/600, 24 px side safe margin, bars 36..604 and
   Y−3..Y+21, 3 px rail at 36/37/38, 1 px dividers (footer divider Y=424), title (40,26) max 480,
   crumb (40,62), More centred 320/400, Back centred 320/430 or slot n.
3. **12-slot budget:** every page ≤12 items; desc+2 headers+7 settings =10 content; desc+header+
   8 settings; no page with 10 settings + desc + header + More + Back (14 impossible).
4. **Selection:** normal bar + 3 px sunset rail, label X=57; armed solid `#FFF9CB` + night text
   `[press again]`, no blink; no arrow on page rows (arrow only screen 27); tabs read-only and
   not pill-shaped.
5. **Motion:** 140 ms selection/underline, 120 ms page-in fade + 4 px slide, 90 ms armed fill;
   snap on >3 rows/page change/rebuild; no writes in draw; no bounce/pulse/parallax; reduced
   motion/clock unavailable snaps.
6. **Content/state:** all 29 sections/361 rows; markers `[LOCKED]/[RESTART]/[GATED]/[MODIFIED]/
   [RO]/[OFF]/[ERROR]` with exact colours; zero mod name and zero `+` hook glyph in drawn strings;
   slot-4 restore diff=0; CFont restore; no receipt flood; ImGui unchanged.

### 5.2 Screenshot checklist (all UNVERIFIED until runtime)

Root (title `GRAPHICS`, 8 categories + Back, read-only breadcrumb, selected bar on `Post-processing`
and on `System`), category page with `More >` and Back, section page with desc + 2 group headers +
7 settings + More + Back (`Water` example), row-options page, preset details + armed confirm
(`Apply Vanilla+QoL [press again]` solid cream), System tools, Modified/Settings keys/Info/Diag,
Shields, screen-27 `ADVANCED SETTINGS` + native arrow, pause-after-close vanilla Display, and a
mid-motion clip if possible; 640×448 and 1920×1080.

### 5.3 Risks and mitigations

| Risk | Mitigation |
|---|---|
| Pricedown lowercase/title width (max 480 px) | Uppercase at format boundary if atlas lacks lowercase; truncate with `...`; runtime screenshot; fallback `FONT_GOTHIC` only if Pricedown fails |
| `+` maps to hook glyph (`menu_native.cpp:44-49`) | Sanitize `+` -> ` PLUS` in labels/desc/values; no `+` in drawn copy; audit literals |
| 12-slot budget / desc+headers | Keep current builder; per-section audit; never promise 10 settings + desc + header; cap AddItem 12 |
| Footer/Back collision | Left note ends < X=260 (≤24 chars) when Back at Y=430, else < X=520; helper untouched; divider at 424 |
| `CSprite2d::DrawRect` layering/state | Draw all rects before text; SEH; verify in-game; fallback single `vi-night` fill; never write `m_BackgroundSprite` |
| Clock writes in draw / wrap / first frame | Clocks written only in input/open/rebuild; draw reads only; unsigned wrap-safe; snap on first frame/rebuild/reduced motion |
| Mouse hover band vs bar (Y..Y+26) | Bar lives inside 26 px hover band (Y−3..Y+21); no input or row Y changes |
| Shared label/desc edits drift ImGui | Default native-only sanitizer; `menu_sections.cpp` wording only if approved, one writer |
| Slot-4 unexpected exit | Do not touch backup/restore, fail-closed open, stale reset, hooks; retest pause/close/ESC |
| Bundle framing / asset risk | Text-only `VI`/`LAUNCH SERIES`; no logo bitmap/palm/third-party art; zero mod name in draw path |
| P4 texture/device loss | Default defer; if approved, fallback CFont/rect icons, release on device loss/uninstall |

## 6. Open decisions (max 10)

| # | Decision | Recommendation |
|---:|---|---|
| 1 | Bundle mark `VI` / `LAUNCH SERIES`: text shell mark vs omit | **Include text-only** if top-right does not crowd eyebrow; otherwise omit |
| 2 | Footer left note: implement optional note/reason vs omit | **Implement after P2** if bridge note lookup is stable; 24-char cap when Back at Y=430 |
| 3 | Marker copy: normalise to `[LOCKED]/[RESTART]/[GATED]/[MODIFIED]` vs keep old strings with mapped colours | **Normalise**; fall back to colour-mapping if a copy freeze forbids renaming |
| 4 | Root title case: `GRAPHICS` vs `Graphics` | **`GRAPHICS` at format boundary** if Pricedown needs; registry label stays `Graphics` internally |
| 5 | v1.5 pixel-grid icons: none vs six rect pictograms on root hub | **None in v1**; revisit after first screenshots |
| 6 | Display font: Pricedown vs Latin custom bitmap display font | **Pricedown**; custom display font only if screenshot shows it reads too "SA" |
| 7 | Sunset wash: omit vs optional bottom-right 12-band wash ≤16% | **Optional subtle wash** if draw-call/perf check passes; else omit |
| 8 | 7-tab IA: drop in v1 vs revisit as Tier B later | **Drop in v1** (research wins); revisit only if installing interactive L1/R1 tabs is approved |
| 9 | Wording edits: native-only sanitize vs shared `menu_sections.cpp` labels/desc | **Native-only sanitize**; shared desc wording only as a separate approved wave |
| 10 | Tier B deferrals: confirm all six stay out of v1 | **Confirm all six deferred**: rounded 9-slice pill, per-row icon atlas, full custom UI font, gradient title fill, blurred live scene, interactive L1/R1 tabs |

## V-wave dispatch manifest

| Agent id | One-line scope | Files touched | Validation | Depends-on |
|---|---|---|---|---|
| V1 | P0 tokens/helpers/DrawRect wrapper/clock POD scaffolding | `src/core/menu_native.cpp` | `fast_build`; `[NativeMenu] style init version=1 spec=style-v1 ...`; existing receipts unchanged | archive baseline |
| V2 | P1 rows/type/palette/wide bar+3px rail/hairlines/state base | `src/core/menu_native.cpp` | build; all 29 section pages; 12-slot budget; no mod name; `style layout` | V1 |
| V3 | P1 wave check: budget/truncation/arrow/build audit | `docs/reports/*` only | static audit + build log + receipt check; no code edits | V2 |
| V4 | P2 shell chrome: eyebrow/bundle mark/Pricedown title/read-only crumbs/footer divider | `src/core/menu_native.cpp` | build; crumb ≤3 segments; title ≤480 px; root `GRAPHICS`; screen-27 arrow | V2 |
| V5 | P2 markers/armed solid/footer note/copy normalisation | `src/core/menu_native.cpp` | build; marker colours; armed `[press again]` no blink; copy grep no mod name | V4 |
| V6 | P2 wave check: chrome/marker/armed/copy audit | `docs/reports/*` only | static audit + screenshots checklist prep; no code edits | V5 |
| V7 | P3 motion clocks (input/open/rebuild writes) + 140/120/90 ms draw easing | `src/core/menu_native.cpp` | build; no clock writes in draw; snap rules; CFont restore; no-flood receipts | V5 |
| V8 | P3 backdrop: vi-night fill + 24 bands + optional wash + keyline | `src/core/menu_native.cpp` | build; 640×448/1080p perf; never write `m_BackgroundSprite`; CFont restore | V7 |
| V9 | P3 wave check: state/clock/no-flood/perf audit | `docs/reports/*` only | static audit + receipt grep + rollback check; no code edits | V8 |
| V10 | P4 optional v1.5 rect icons or Latin display font; Tier B list deferred | `src/core/menu_native.cpp` or new TU/resource/`vcxproj` only if approved | build/fallback/alt-tab; otherwise manifest records deferred | user decision |
| V11 | P5 acceptance: deploy/receipt/screenshot checklist | `docs/reports/*` only | ASI bytes/mtime/sha256; screenshot checklist; receipt grep | V8, V9 |
| V12 | P5 closeout: report, MASTER-TODO/next-lanes, rollback archive | docs only | docs cross-ref update; rollback pointer verified | V11 |

---

Lane: doc-writer. Deliverable: `docs/plans/gta6-look-menu-rearrangement-plan.md` only.
Reconciled to `docs/reports/gta6-menu-visual-research.md` (Style Spec v1); research wins all
disagreements recorded above. No code, build or runtime claim; layout/motion acceptance remains
`[T2]/UNVERIFIED` until in-game capture.

Fix type: docs | Duration: 2026-12-25T17:34:00Z-2026-12-25T17:37:01Z | Files: docs/plans/gta6-look-menu-rearrangement-plan.md
