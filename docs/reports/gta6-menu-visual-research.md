# GTA VI bundle menu visual research — San Andreas Remastered settings shell

Status: docs-only research + visual spec. Lane: doc-writer. Write scope: this file only.  
Snapshot: 2026-12-25 UTC. No source edited, no build run, no runtime screenshot captured.  
Repo anchors (implementation evidence, not user-facing copy): `src/core/menu_native.cpp`,
`docs/reports/native-menu-art-direction.md`, `docs/reports/native-menu-vanilla-conventions.md`,
`docs/reports/menu-benchmark-research.md`, `docs/plans/native-menu-perfection-plan.md`,
`docs/reports/native-menu-debrand.md`.

## Bundle framing

**Design fiction for this spec:** pretend *San Andreas Remastered* ships as an official companion title inside the GTA VI launch bundle on PS5 / Xbox Series X|S (2026), drawn by the same Rockstar UI team as GTA VI. It is not a third-party overlay or an external skin; it is one product family with GTA VI.

The shell therefore uses **one Rockstar design system shared by both titles**: Pricedown for display / brand, a clean UI sans for controls, a near-black night ground with pastel lights and a sunset accent ramp, flat translucent panels, one wide bar-style focus treatment, short eased motion, and footer prompts. GTA VI contributes the sunset-and-neon identity and its settings grammar (tabs, grouped rows, wide selection highlight, bottom restore actions). *San Andreas Remastered* contributes the SA-native interaction model: the slot-4 page swap, 12-slot table, row list, and vanilla input/sound contract.

All proposed drawn UI strings are official-product copy (`GRAPHICS`, `WATER`, `SETTING OPTIONS`, `VANILLA+QOL`, etc.). **No third-party or external-menu branding appears in any drawn string.** The bundle mark is the only added shell brand (`VI` / `LAUNCH SERIES`); page and row labels stay content-owned. This is a requested framing, not a claim that such a product exists.

## Verdict

The remaster can read as a GTA VI launch-bundle sibling without changing one SA navigation rule. Keep the byte-verified draw / process / switch hooks, the slot-4 page swap and backup, the 12-slot table, the 30 px row pitch, action/type values, sounds, helper text and press-twice confirm flow; replace only the **skin**. That means a `#0D0C1A` night ground with a subtle dusk gradient and short sunset keyline, Pricedown page titles over `FONT_MENU` body text in cream/lavender, a wide translucent cream selection bar with a 3 px sunset rail (no pill, no arrow on page rows), 1 px lavender hairlines, a read-only breadcrumb/tab strip, 100–180 ms ease-out motion driven by an input-hook clock, solid-cream armed-confirm rows, and a footer band that keeps vanilla `DisplayHelperText`. Everything in the cheap tier is colours, type choice, geometry and `DrawRect` rectangles on the existing front-end drawing path; the ideas that would need a new texture, a custom font atlas, a backbuffer copy or a new input paradigm (blurred live scene, rounded pills, per-row icon atlas, interactive L1/R1 tabs) are deferred and ranked below.

## Research method and tags

- Web research run 2026-12-25. Official Rockstar pages and support articles were preferred; direct fetch succeeded for `rockstargames.com/VI`, while `rockstargames.com/VI/media` was read from its search-result description. Two `support.rockstargames.com` article fetches timed out; their claims below rely on the search-result excerpt plus corroborating walkthroughs. Screenshots described by third parties were **not** independently verified.
- Tags: `[verified]` = official Rockstar page/statement or named repo `file:line`; `[inferred]` = secondary measurement/analysis, or a design translation from that evidence. Token names and numeric choices introduced in "GTA VI Style Spec v1" are design decisions, not official Rockstar assets.
- Repo evidence remains **T2** (static disasm / gta-reversed agreement, no gameplay screenshot): `native-menu-art-direction.md:4`, `native-menu-vanilla-conventions.md:4`.

## What makes a UI read as "shipped with GTA VI"

| Cue | Evidence | What the remaster shell borrows |
|---|---|---|
| Night ground, pastel lights | Official site measured at near-black `#0D0C1A` with light lavender, cream, pink, peach, lime and aqua; page ground stays dark while lights change. `[inferred]` (secondary measurement, official site visit) | `vi-night` ground; cream/lavender text; pastel tokens only for state accents. |
| Sunset ramp | Official VI mark runs blue → purple → magenta → pink → coral → orange; palm silhouettes and white wordmark; cover palette pastel pink, purple, teal, orange. `[inferred]` (secondary measurements / cover report) | Six-stop `Sunset` ramp for keyline, rail, active tab underline; never body text. |
| Sun-bleached Vice City / neon | Cover art, logo and official site repeat pastel pink, purple, teal and orange over a night ground; the site pairs neon-bright lights with a near-black stage. `[inferred]` (secondary cover / palette reports) | Aqua `#B8F0EA` is the teal/neon note; pastel lights sit on night. Keep the mood sun-bleached and modern, not heavy 80s chrome. |
| Pricedown heritage | Rockstar UI leads tell Creative Bloq the iconic Pricedown font, minimap, wanted stars and Wasted screen are the signatures kept while making the UI "fresh, contemporary". `[inferred]` (secondary interview report) | `FONT_PRICEDOWN` for page titles and the bundle `VI`; `FONT_MENU` for all settings content. |
| Tabbed settings shell | Official support lists GTA VI Settings categories: Control Scheme, Controller, Gameplay, Display, UI, Camera, Audio, Account. `[inferred]` (official support snippet; direct fetch timed out) | A **read-only** breadcrumb/tab strip under the title; no new L1/R1 binding. |
| Wide bar selection + broad white highlight | Pause-menu capture analysis describes a wide translucent bar with icons over an illustrated background; the settings analysis describes a broad white highlight on a dark panel. `[inferred]` (secondary, captures unverified) | Wide translucent cream selection bar on page rows; solid cream `#FFF9CB` bar for armed confirm. |
| Flat, minimal, disappears | UI leads: UI should be there when needed, not distracting; one press and gone; in-hand phone; accessibility considered from the outset. `[inferred]` (secondary interview report) | Minimal chrome, no decorative panels per row, no always-on effects; motion is short and never blocks input. |
| Grouped long lists + bottom actions | A GTA VI settings walkthrough lists many grouped rows per tab (e.g. 70 UI options in four groups) with **Restore All** / **Restore Default** at the bottom. `[inferred]` (secondary walkthrough) | Group headers + section description; row-options page keeps reset actions first; Back stays reachable. |
| Accessibility baseline | Official accessibility article lists adjustable text size, colorblind modes, subtitle background/speaker names, HUD visibility; GTA VI supports larger UI text. `[inferred]` (official support snippet; direct fetch timed out) | High-contrast cream/lavender-on-night palette; never colour-only state; big 18 px base row text; no parallax / heavy animation. |

Peer-menu conventions support the same direction without being copied literally: Cyberpunk 2077's tab navigation is criticised when tabs shift position, so tabs should stay fixed; Forza Horizon 5 exposes increased menu text size and high-contrast backdrops; Spider-Man 2 lets players disable UI parallax; Fortnite uses top tabs with L1/R1 and subheadings/explanations, but its menu depth is criticised. The takeaway for a 640×448 SA page is: **fixed, quiet tab strip; readable rows; explanations near the selection; no motion that competes with reading.** `[inferred]` (secondary reviews / UX analyses)

## Native capability envelope

The host is `src/core/menu_native.cpp`, a slot-4 page host with no D3D9 hook (`menu_native.cpp:12`). Current drawing is `CFont` + the vanilla selection-arrow sprite + `DisplayHelperText` only (`menu_native.cpp:2893-2994`, `3049-3229`). The 12-slot budget and per-page builders are real and must be respected.

| Can do today / cheaply | Evidence | Cannot do in v1 (without new subsystem) |
|---|---|---|
| Four CFont faces (`FONT_GOTHIC=0`, `FONT_SUBTITLES=1`, `FONT_MENU=2`, `FONT_PRICEDOWN=3`), arbitrary colour/scale/edge/orientation, `GetStringWidth`. | `native-menu-art-direction.md:89`; `menu_native.cpp:146-174`. | Native letter-spacing / tracking. Simulate with uppercase + optional per-glyph `GetStringWidth` drawing (medium); never pad row labels with spaces. |
| CFont base-state snapshot/restore around the page draw. | `menu_native.cpp:57-61`, `2865-2890`. | External TTF loading or changing the built-in font atlas. Custom bitmap font needs a D3D9/RwTexture atlas (costly). |
| Vanilla `CSprite2d` draw call `0x728350` for existing sprites (`m_aFrontEndSprites[0]` arrow, 23/24 mouse). | `menu_native.cpp:176`, `2918-2952`; `native-menu-art-direction.md:41-54`. | Category/row icons: the 25 sprite slots contain no category icon set (`native-menu-art-direction.md:45-54`). |
| `CSprite2d::DrawRect` (`0x727B60`) is the vanilla filled-rect primitive used by `DrawBackground`/sliders. `[inferred: address from art-direction, not yet called by menu_native]` | `native-menu-art-direction.md:34,65,123`. | Rounded pills / corner radius; true gradients or gradient text fill. Use stacked 1 px–several-px rect bands; rounded shapes need a 9-slice texture (costly). |
| Arbitrary axis-aligned 1 px lines, bars, rails, bands, and a full-frame backdrop painted **over** the already-drawn black + back7. | `native-menu-art-direction.md:30-34`; `menu_native.cpp:3049-3064`. | Live darkened game scene behind the menu: `DrawBackground` has already filled black and drawn back7 before our hook (`art-direction.md:33-34`). Blurred scene needs an earlier hook / backbuffer copy (costly). |
| Per-frame read of `GetTickCount`, static animation clocks written on input/page-open, read-only draw. | `menu_native.cpp:104-110` (existing tick/window pattern), `3049-3064`. | Writes in draw; modal stack; free scrolling; per-row text clipping. Use truncation, More/Back pagination, press-twice confirms. |
| 12-slot table, action types 102 row / 5 menu / 2 back / 20 skip, item types 11/12, action-driven vanilla sounds and `DisplayHelperText`. | `menu_native.cpp:63-79`, `3333-3387`; `native-menu-vanilla-conventions.md:49-62`; `native-menu-art-direction.md:39,69,93-98`. | New screen indices (43-entry table is full); new tab input mode; custom helper strings (helper is GXT key-driven). |
| Desc/group rows and press-twice confirm pages already exist. | `menu_native.cpp:1090-1157` (preset confirm), `1225-1379` (row options), `2538-2628` (desc/group consume slots); `native-menu-perfection-plan.md:1450-1516`. | A 10-settings + description + header + More + Back page: that is 14 slots, over the hard cap of 12. |

Current drawn copy is already de-branded: `Graphics` / `ADVANCED SETTINGS` (`menu_native.cpp:53-55`), with neutral page vocabulary recorded in `native-menu-debrand.md:13-23`. The art pass must not undo that neutrality by adding any external product name.

## GTA VI Style Spec v1

### 1. Palette

**Core tokens.** Values marked `rgba(...)` are drawn with alpha over the panel/backdrop; the solid fallback is given where useful.

| Token | Value | Role | Notes |
|---|---|---|---|
| `vi-night` | `#0D0C1A` | Primary background, scrim, text on solid bars | Official-site night ground, measured. `[inferred]` |
| `vi-dusk-top` / `vi-dusk-bottom` | `#1F1F38` / `#0C0D1B` | Full-frame dusk gradient | Official-site measured gradient range. `[inferred]` |
| `vi-panel` | `rgba(20,19,38,0.88)` (solid `#141326`) | Translucent content panel | Derived from dusk; dark enough for text. |
| `vi-panel-border` | `rgba(204,194,245,0.22)` | 1 px panel edge / strong hairline | Lavender at 22%. |
| `vi-divider` | `rgba(204,194,245,0.14)` | 1 px row/group/footer dividers | Same 1 base-px weight everywhere. |
| `vi-selected-bar` | `rgba(255,249,203,0.16)` | Normal selected-row fill | Over `#141326` ≈ `#3A3840`; cream text still ≈ 10.8:1. |
| `vi-selected-solid` | `#FFF9CB` | Armed / confirm row fill | Broad white/cream highlight; text flips to `vi-night`. |
| `vi-rail` | `#FFB2C6 → #FF8C70 → #FF914D` | 3 px left rail on selected/armed rows | Three 1 px vertical bands; pastel pink + logo coral/orange. |
| `vi-text-title` | `#FFF9CB` | Page title, selected label/value, headings | Cream; 18.1:1 on night. `[inferred]` |
| `vi-text-body` | `#CCC2F5` | Normal row label/value | Lavender; 11.6:1 on night. `[inferred]` |
| `vi-text-secondary` | `rgba(204,194,245,0.72)` (≈ `#9C95BE`) | Eyebrow, tab strip, group headers, description, footer | ≈ 6.9:1 on night. |
| `vi-text-disabled` | `rgba(204,194,245,0.34)` (≈ `#55516E`) | Read-only / disabled values and messages | ≈ 2.6:1; never the sole carrier of meaning. |
| `vi-text-on-solid` | `#0D0C1A` | Text on `vi-selected-solid` | 18.1:1 on cream. |
| `vi-pink` | `#FFB2C6` | `[LOCKED]`, bundle `VI` mark, focus accent | Pastel light. `[inferred]` |
| `vi-peach` | `#FFD4A8` | `[RESTART]`, warnings, section-OFF note | Pastel light. `[inferred]` |
| `vi-aqua` | `#B8F0EA` | `[GATED]`, informational status | Pastel light. `[inferred]` |
| `vi-lime` | `#E6FFA3` | `[MODIFIED]`, saved/success status | Pastel light. `[inferred]` |
| `vi-coral` | `#FF8C70` | Error / destructive action text | 8.5:1 on night. `[inferred]` |
| `vi-focus-ring` | `rgba(255,249,203,0.55)` | Optional 1 px focus outline if a row loses its bar | Redundant with bar + rail; never used instead of the bar. |

**Sunset ramp (UI accent).** Six stops sampled from the official logo gradient, adapted as the recurring accent system. `[inferred]` (secondary measurements; official logo sampling varies slightly by method).

| Stop | Hex | Use |
|---|---|---|
| Dusk | `#4C5FCA` | Ramp start; 2 px top keyline segment 1 |
| Orchid | `#813DBB` | Keyline segment 2; never small text |
| Flamingo | `#CC46A0` | Keyline segment 3 / large accent only |
| Coral | `#F76685` | Keyline segment 4; active-tab underline centre |
| Tangerine | `#FF885F` | Keyline segment 5 / selectable rail highlight |
| Amber | `#FFA948` | Keyline segment 6; dark-text accent only |

Alternate measurement of the logo (`#395FCE → #5F40C0 → #973BC0 → #D232C0 → #FF8395 → #FF8C70 → #FF914D`, outline `#1E002E`) describes the same blue→purple→magenta→pink→orange family. Use the six-stop table in UI; do not mix both ramps in one page. The ramp is for keylines, rails, underlines and large shapes; **never body text, row values, or status markers**.

### 2. Typography

CFont has four fixed faces; tracking is not a CFont property (`native-menu-art-direction.md:89`). Scale values are base-canvas units (640×448); `GetHeight() = 18 × scaleY`, stretched by `StretchX/Y` at runtime.

| Role | Face | Scale X / Y | Base height | Colour | Edge / drop | Notes |
|---|---|---|---|---|---|---|
| Brand eyebrow | `FONT_MENU` | `0.36 / 0.55` | ≈ 10 px | `vi-text-secondary` | edge 0 | Uppercase: `GRAND THEFT AUTO · SAN ANDREAS REMASTERED`. Optional +1.2 px tracking via per-glyph draw (medium). |
| Bundle mark | `FONT_PRICEDOWN` | `0.70 / 1.10` | ≈ 20 px | `vi-pink` | edge 1 + drop `vi-night` | Right-aligned at X=604, Y=18: `VI`; tiny `LAUNCH SERIES` beneath in `FONT_MENU 0.30/0.45`. |
| Page title | `FONT_PRICEDOWN` | `0.95 / 1.65` | ≈ 30 px | `vi-text-title` | edge 1 + drop `vi-night` | Left at X=40, Y=26. One line, max width ≈ 480 px; registry label unchanged (uppercase at the string boundary only if the Pricedown atlas lacks lowercase; verify at runtime). |
| Tab / breadcrumb | `FONT_MENU` | `0.42 / 0.62` | ≈ 11 px | active `vi-text-title`; inactive `vi-text-secondary`; `/` separator muted | edge 0 | X=40, Y=62; active underline 2 px at Y=74 using the sunset ramp (3 segments). Read-only. |
| Group header | `FONT_MENU` | `0.52 / 0.80` | ≈ 14 px | `vi-text-secondary` | edge 0 | Uppercase; X=57 in a normal row slot. Optional 1 px divider under the header. Consumes a slot. |
| Section description | `FONT_SUBTITLES` | `0.46 / 0.85` | ≈ 15 px | `vi-text-secondary` | edge 0 | X=57; single line, ellipsis at 520 px. Consumes a slot. Sentence case. |
| Row label | `FONT_MENU` | `0.70 / 1.00` | 18 px | selected `vi-text-title`; normal `vi-text-body`; non-selectable `vi-text-secondary`; disabled `vi-text-disabled` | edge 0; if runtime legibility fails, edge 1 + drop `vi-night` | X=57, Y=`100 + 30·i`. Keep 0.70/1.00 so the 26 px hover band and 30 px pitch stay aligned. |
| Row value | `FONT_MENU` | `0.70 / 1.00` | 18 px | inherits row colour; disabled `vi-text-disabled`; state markers use their accent | edge 0 (fallback edge 1) | Right-aligned at X=600, same Y as label; no value on centred More/Back rows. |
| State marker | `FONT_MENU` | `0.50 / 0.75` | ≈ 13.5 px | `vi-pink` / `vi-peach` / `vi-aqua` / `vi-lime` / `vi-text-secondary` | edge 0 | Uppercase brackets: `[LOCKED]`, `[RESTART]`, `[GATED]`, `[RO]`, `[MODIFIED]`. Appended to label or value; never colour-only. Keeps inside the 520 px label budget. |
| Confirm / armed row | `FONT_MENU` | `0.70 / 1.00` | 18 px | `vi-text-on-solid` | edge 0 | On `vi-selected-solid` bar; `[press again]` suffix in the same row; no blink. |
| Footer left note | `FONT_MENU` | `0.40 / 0.60` | ≈ 11 px | `vi-text-secondary` | edge 0 | X=40, bottom at `H−10`; ends before X=520, and before X=260 (≤ 24 chars) whenever Back sits at Y=430. Optional (medium). |
| Footer helper | vanilla `DisplayHelperText` | `0.40 / 0.60` | ≈ 11 px | vanilla white + alpha fade (unchanged) | edge 0 | Right-aligned X=610, bottom `H−10`; never replaced by a custom help widget. |

**Tracking rule.** CFont cannot set letter-spacing. Use uppercase and word spacing for the eyebrow/tab strip; if more is needed, draw the eyebrow and bundle label glyph-by-glyph with `GetStringWidth` + a 1.2 px advance (medium cost). Do **not** insert spaces into row labels, values, or `More >` / `Back`.

### 3. Layout grid

Base canvas 640×448, scaled through `StretchX/Y`. Geometry is deliberately close to vanilla so `m_nCurrentScreenItem`, the 26 px mouse hover band and the 30 px pitch keep working (`native-menu-art-direction.md:97`; `native-menu-vanilla-conventions.md:54`).

| Element | X | Y | Notes |
|---|---|---|---|
| Top keyline | 0..640 | 0 | 2 px tall, 6 segments across the sunset ramp; 6 `DrawRect` calls. |
| Brand eyebrow | 40 (left) | 14 | Height ≈ 10 px; ends before the bundle mark. |
| Bundle mark | right edge 604 | 18 | `VI` + tiny `LAUNCH SERIES`; optional shell brand. |
| Page title | 40 (left) | 26 | Height ≈ 30 px, ends ≈ 56; max width 480 px. No wrap. |
| Tab / breadcrumb strip | 40 (left) | 62 | Active underline at Y=74, 2 px; total strip ends ≈ 76. |
| Row grid | label X=57; value right 600 | `100 + 30·i`, i=0..11 | 12 slots max, Y=100..430. Glyph box 18 px; hover band `[Y, Y+26]`. |
| Selection bar | 36..604 (width 568) | `Y−3` .. `Y+21` (height 24) | Square corners (no pill); 3 px rail at X=36..38; 6 px gap to next row. |
| Group header / desc | 57 (left) | normal row Y | Slot-consuming rows; no bar, no value, no arrow. |
| More row | centred X=320 | 400 | Only when >11 entries remain; no value. |
| Back row | centred X=320 | 430 (or slot n) | Vanilla placement; no value; same selected bar when focused. |
| Footer divider | 40..604 | 424 | 1 px `vi-divider`. |
| Footer band | 40..610 | 424..448 | Left note optional; right helper via `DisplayHelperText`. When Back is at Y=430, cap the left note before X=260; otherwise up to X=520. |
| Safe margin | 24 left / 24 right | 12 top / 0 bottom | Bars at 36..604 leave 12 px inside the 24 px margin; title starts at 40. |

**12-slot budget is the hard edge.** Content rows are 10 when `More >` is present, plus `More` + `Back` = 12; on a final page with no More, up to 11 content rows + `Back` = 12. Group headers and section descriptions are **content rows** in the current builder (`menu_native.cpp:2538-2628`), so a page with a description and a header has **8 setting rows + desc + header + More + Back**, not 10 setting rows. A page with 10 setting rows + desc + header + More + Back would be 14 slots and is impossible without changing the engine table.

### 4. Selection style

- **One bar, no arrow on page rows.** Replace the page-row sprite-0 arrow (`DrawSelectionArrow`, `menu_native.cpp:2918-2952`) with a bar at `X=36..604`, `Y−3..Y+21`. Keep the sprite-0 arrow only on the screen-27 entry row so the vanilla Advanced page still feels native. If a fallback arrow is ever needed, tint it `#FFF9CB`.
- **Normal selected row:** `vi-selected-bar` (cream 16%) + 3 px rail (`#FFB2C6`, `#FF8C70`, `#FF914D` as three 1 px bands at X=36, 37, 38) + `vi-text-title` for label and value. The label stays at X=57; bar starts 21 px left of the text, giving generous left padding.
- **Armed / confirm row:** `vi-selected-solid` `#FFF9CB` + `vi-text-on-solid` `#0D0C1A` + `[press again]` suffix. This is the GTA VI "broad white highlight" moment, reserved for press-twice confirmation (`menu_native.cpp:3084-3127`). It expires back to the normal bar after the existing 2 s window; no blinking.
- **Centred More / Back rows** use the same wide bar when focused; only the text alignment is centered. No special narrow bar.
- **Non-selectable rows** (group header, description, message) get no bar and no rail. Group headers/desc use secondary lavender; messages use disabled lavender.
- **Tabs** are not pill-shaped and not focusable. The active breadcrumb segment gets cream text + 2 px sunset underline; inactive segments are lavender at 72%. Pill tabs would need a rounded texture and a new input mode; both are out of v1.
- **No filled highlight on read-only info rows** in row-options; they are muted text + right value only. Action rows use the normal bar.

### 5. Motion rules

Motion is decorative and never gates input. Draw reads static clocks; clocks are written only in the input hook / page-open / rebuild paths (no writes in draw, no heap). Use wrap-safe unsigned `GetTickCount` subtraction, like existing debounce/window code (`menu_native.cpp:103-110`). Easing: `t = clamp((now−start)/dur, 0, 1); eased = 1 − (1−t)³` (ease-out cubic).

| Event | Duration | Behaviour |
|---|---|---|
| Selection bar / active-tab underline move | 140 ms | Interpolate Y from previous row to new row; snap if jump > 3 rows, page changed, or page rebuilt. Text colour switches in the same frame (no ghosted crossfade). |
| Page-in (title/rows) | 120 ms | Fade content alpha 0→255 and slide up 4 base px; input is live immediately. No page-out animation; Back cuts. |
| Armed / confirm fill | 90 ms | Fade bar from `vi-selected-bar` to `vi-selected-solid`; text flips to night. Expiry is a snap. |
| Value / enum change | 0 ms | Snap; no count-up, no ticker. |
| Warning / state marker | 0 ms | Static; no pulse, blink, or bounce. |
| Reduced motion / clock unavailable | 0 ms | Snap instantly. No new user setting in v1; motion is optional by construction. |

Never use spring/bounce, continuous pulse, looping shimmer, parallax, or slides longer than 4 px. Pause menus are urgent: the sweet spot is around 150–200 ms, with the faster end preferred for navigation (`[inferred]` general UX guidance). The spec's 90–140 ms band keeps selection feedback immediate while still visible.

### 6. State styling

| State | Bar / background | Label | Value | Marker / extra |
|---|---|---|---|---|
| Selected | `vi-selected-bar` + 3 px rail | `vi-text-title` | `vi-text-title` | Bar; no arrow on page rows. |
| Armed / confirm | `vi-selected-solid` solid cream | `vi-text-on-solid` | `vi-text-on-solid` (if any) | `[press again]` in label; 2 s window; no blink. |
| Normal | none | `vi-text-body` | `vi-text-body` | — |
| Disabled / non-selectable | none | `vi-text-secondary` (header/desc) or `vi-text-disabled` (message) | none / `vi-text-disabled` | No bar, no arrow; group header uppercase; desc sentence case. |
| Read-only | normal bar if focused; none otherwise | selected/normal colour | `vi-text-disabled` | `[RO]` in muted lavender; row may still be selected for info/options. |
| `[LOCKED]` (hard override) | none (not editable); normal bar only if selectable for info | normal | effective value in `vi-text-disabled` | `[LOCKED]` in `vi-pink`; reason text lives on row-options/footer, not colour-only. |
| `[RESTART]` | normal bar when selected | normal/selected | normal value | `[RESTART]` in `vi-peach`; also page-level notice in desc row/footer when relevant. |
| `[GATED]` (inactive gate) | normal bar when selected | normal | value in `vi-text-disabled` | `[GATED]` in `vi-aqua`; row stays editable. |
| `[MODIFIED]` | normal bar when selected | normal | normal value | `[MODIFIED]` in `vi-lime` or a 3 px lime dot after label; optional if copy budget is tight. |
| Section OFF | title suffix `(OFF)` | title normal | values dimmed | `[OFF]` note in `vi-peach` in description/footer; rows stay selectable/editable. |
| Error | none | `vi-coral` message | — | `[ERROR]` only where a message is drawn; vanilla error sound unchanged. |

Marker copy note: the current draw path emits `[OVR]`, `[GATED]`, `[lock]`, `[RO]` and `(restart)` (`menu_native.cpp:3134-3192`). This spec normalises the visual vocabulary to uppercase brackets (`[LOCKED]`, `[RESTART]`, `[GATED]`, `[RO]`, `[MODIFIED]`). If a copy freeze forbids renaming, map the token colours to the existing strings and keep semantics identical; do not make state colour-only.

### 7. Backdrop treatment

**V1 recipe (cheap → medium, no new asset):**

1. Full-frame `vi-night` fill (`#0D0C1A`) at `{0,0,w,h}`. This is drawn by the page after `DrawBackground` has already filled black and drawn `back7`; it visually replaces the black frame + 256×256 top-right back7 panel **without changing `m_BackgroundSprite`** (`native-menu-art-direction.md:30-34`). Never draw sprite 13–19 or write `0xBA8298`.
2. 24 horizontal bands from `#1F1F38` at the top through `#0D0C1A` around 55% to `#0C0D1B` at the bottom. 24 `DrawRect` calls; banding is acceptable at this subtle delta. If draw-call budget matters, 12 bands is the floor.
3. Optional sunset wash at bottom-right: 12 vertical bands inside `X=360..640, Y=260..448`, using Coral/Tangerine/Amber at 0–16% alpha (maximum 16%); never behind row text at more than 16%. Keep it quiet: the night ground stays the dominant colour.
4. 2 px top keyline: six `DrawRect` segments across X=0..640 using the sunset ramp.
5. Optional tiny `VI` bundle mark at top-right (text, not texture); no palm silhouette, no logo bitmap, no noise grain in v1.

**Why not a darkened game scene?** `DrawBackground` fills the full frame black and draws back7 before calling `DrawStandardMenus` (`native-menu-art-direction.md:33-36`). To show the live scene, the art pass would need to hook the black-fill branch or capture a frame before it is covered. That is a new hook/state risk, not a skin change.

**Blurred snapshot feasibility:** costly / defer. A real glass blur needs a backbuffer copy before the menu, a downsample + separable blur, D3D state save/restore, device-loss handling, and a fallback when the copy fails. It buys little at 640×448 with a 12-row list; the night-gradient + sunset-wash recipe already reads as the GTA VI "dark panel over a sunlit world" without any of that risk.

### 8. Iconography

The vanilla sprite array has 25 slots: 0 arrow, 1–12 radio, 13–19 backdrops, 20 map, 21–22 unused back8 strips, 23–24 mouse/crosshair (`native-menu-art-direction.md:45-54`). There are **no category or row icons**. GTA VI's pause menu pairs icons with labels (`[inferred]` secondary capture analysis), but that does not justify an icon atlas in v1.

| Tier | Proposal | Cost / verdict |
|---|---|---|
| v1 | Zero per-row icons. Hierarchy comes from the 3 px rail, wide bar, uppercase group headers, 1 px dividers, tab underline and state markers. `More >` keeps its text chevron; `Back` is text. | Cheap; ship first. |
| v1.5 (optional) | Six 10×10 base-px pixel-grid pictograms drawn from 1–6 axis-aligned `DrawRect`s each (sun / ripple / car / lamp / shield / gear), 2 px cells, lavender or cream; root hub and category headers only; labels shift to X=68 when an icon occupies 44..54. No texture, no atlas, no ownership. | Medium; art-review first. |
| Deferred | 32×32 alpha texture atlas (6–8 glyphs) via D3D9/RwTexture; requires texture creation, tinting, device-loss rebuild and release ownership. | Costly; not v1. |

Do not repurpose the blue-grey arrow sprite as a category icon; it is a single right-pointing marker with baked art (`native-menu-art-direction.md:47`). Do not draw ASCII punctuation as fake icons in row labels.

### 9. Shell copy and brand lockup

| Where | Proposed drawn copy | Notes |
|---|---|---|
| Top-left eyebrow | `GRAND THEFT AUTO · SAN ANDREAS REMASTERED` | `FONT_MENU 0.36/0.55`, uppercase, secondary lavender. |
| Top-right bundle mark | `VI` + `LAUNCH SERIES` | Text in Pricedown + tiny FONT_MENU; pink/cream; optional if the shell gets too busy. |
| Root title | `GRAPHICS` | Current de-branded root title is `Graphics` (`menu_native.cpp:53`); keep the word, switch face to Pricedown and case at the string boundary if needed. |
| Screen-27 entry row | `ADVANCED SETTINGS` (or `GRAPHICS SETTINGS`) | Neutral; no brand name; native arrow remains on this row. Current constant is `ADVANCED SETTINGS` (`menu_native.cpp:54`); de-brand report records `GRAPHICS SETTINGS` (`native-menu-debrand.md:17`). Either is acceptable; keep one. |
| Page title | Registry category/section label (e.g. `Post-processing`, `Water`, `SSAO`) | Do not rename registry labels in the art pass; uppercase only at format boundary if Pricedown requires it. |
| Footer | Vanilla GXT helper (`FET_MIG`, `FEH_JMP`, `FEH_BPO`) + optional left note | No custom help bar replacing the helper. |
| Page/row labels | Existing neutral copy (`Presets`, `Custom configs`, `Reset all settings`, `Setting options`, `Open advanced editor`, etc.) | Keep `native-menu-debrand.md:25-81` vocabulary. **No external product name, no third-party terminology, no "overlay" in drawn UI; "Advanced editor" stays a neutral destination label if it must remain.** |

Do not add any external brand to any drawn string; the bundle mark is the only added shell identity.

### 10. What stays SA-native

1. **Hook set and call sites:** draw hook at `0x57BA58` → `DrawStandardMenus(1)`, process hook at `0x576FE0`, switch hook at `0x573680`; byte-verified install and fail-closed restore (`menu_native.cpp:12`, `native-menu-vanilla-conventions.md:62`; `native-menu-perfection-plan.md:350-353`).
2. **Slot-4 page swap + backup/restore:** screen 4 table is rewritten in place; screen 27 row 7 opens the root; Back restores the vanilla Display table byte-for-byte; no new screen index, no table-pointer corruption (`menu_native.cpp:3333-3387`; `native-menu-perfection-plan.md:203`).
3. **12-slot table:** `NativeMenuItem` 0x12-byte layout, 12 items per screen, action 102 for custom rows, 5 for menu actions, 2 for Back, 20 for skip; types 11/12; align 1/2/3→font 1/2/0 (`menu_native.cpp:63-79`, `122-140`, `3350-3383`).
4. **Navigation and cursor semantics:** Up/Down wrap skipping `MENU_ACTION_SKIP(20)`, Left/Right step with 200 ms repeat, wheel, Accept, Esc/Back, `parentItem` cursor memory; mouse hover selects by Y band only (`native-menu-vanilla-conventions.md:49-60`; `native-menu-perfection-plan.md:745-752`).
5. **Vanilla sounds:** HIGHLIGHT 3, SELECT 1, BACK 2, ERROR 4, START 0, NOISE_TEST 5 via `0x506EA0`; no new SFX (`native-menu-art-direction.md:39`; `native-menu-vanilla-conventions.md:55`).
6. **Helper footer:** `DisplayHelperText(self,NULL)` remains the last call; helper key is action-derived (`FEH_BPO` on Back, `FEH_JMP` on More/menu, `FET_MIG` default); fade logic stays vanilla (`native-menu-art-direction.md:69`; `menu_native.cpp:3222-3229`).
7. **Page model:** 8 categories (`Main`, `General`, `Post-processing`, `Water & World`, `Vehicle & Peds`, `Lighting & Shadows`, `Advanced`, `System`), Tools/System actions, presets, row-options, reset confirm, changed, info, diagnostics, named configs, and press-twice confirms all remain (`menu_native.cpp:225-238`, `810-833`; `native-menu-perfection-plan.md:738`).
8. **SA-native rigour:** CFont state saved/restored around the page draw (`0xC71A60..0xC71A9C`), no heap or per-frame allocation, bounded label/value buffers, truncation with `...`, SEH fences, no Config/INI writes in draw, no new textures/sprites required by v1 (`menu_native.cpp:57-61`, `2865-2890`; `native-menu-perfection-plan.md:831-834`).

## ASCII wireframes

Legend: `▌` = selected row with wide bar + 3 px sunset rail; `█` = armed confirm row with solid cream bar; `═` = active tab underline; `─` = 1 px divider. Frames are 640×448 base coordinates, not pixel art. Row text starts at X=57; values end at X=600; bars run X=36..604. `More` is at Y=400; when `More` is present, `Back` is at Y=430. Without `More`, `Back` sits at `RowY(n)` (the next slot).

### Root hub

```
+--------------------------------------------------------------------+
| GRAND THEFT AUTO · SAN ANDREAS REMASTERED           VI  LAUNCH     |  y=14 eyebrow / bundle mark
| GRAPHICS                                                           |  y=26 title (Pricedown)
| GRAPHICS                                                           |  y=62 tab strip
| ════════                                                           |  y=74 active underline
|                                                                    |  y=92
|   Main                                                             |  y=100
|   General                                                          |  y=130
| ▌ Post-processing                                                  |  y=160  selected bar x36..604
|   Water & World                                                    |  y=190
|   Vehicle & Peds                                                   |  y=220
|   Lighting & Shadows                                               |  y=250
|   Advanced                                                         |  y=280
|   System                                                           |  y=310
|                         Back                                       |  y=340  Back centered
|                                                                    |
| ────────────────────────────────────────────────────────────────── |  y=424 1px divider
| NOTE: selected row description             HELPER: FEH_JMP         |  y=430 footer band
+--------------------------------------------------------------------+
```

8 category slots + Back = 9 used; 3 slots free. No counts are invented on the right in v1. The bar can sit on whichever row is selected; `Post-processing` is shown to exercise a long label.

### Category list page

```
+--------------------------------------------------------------------+
| GRAND THEFT AUTO · SAN ANDREAS REMASTERED           VI  LAUNCH     |  y=14
| POST-PROCESSING                                                    |  y=26
| GRAPHICS  /  POST-PROCESSING                                       |  y=62
|                  ═════════════                                     |  y=74
|                                                                    |  y=92
|   SMAA                                                             |  y=100
|   SSAO                                                             |  y=130
|   Depth of field                                                   |  y=160
|   Bloom                                                            |  y=190
|   Motion blur                                                      |  y=220
|   God rays                                                         |  y=250
|   Sun shafts                                                       |  y=280
| ▌ Height fog                                                       |  y=310  selected
|   Tonemap                                                          |  y=340
|   Film grain                                                       |  y=370
|   More ›                                                           |  y=400  More
| ────────────────────────────────────────────────────────────────── |  y=424 1px divider
|                          Back                       HELPER: FEH_JMP |  y=430  Back + helper share band
+--------------------------------------------------------------------+
```

10 section rows + `More >` + `Back` = 12/12 slots. Tab strip is breadcrumb-only; L1/R1 do nothing.

### Section list page (10 content slots + More + Back, with group header + description)

```
+--------------------------------------------------------------------+
| GRAND THEFT AUTO · SAN ANDREAS REMASTERED           VI  LAUNCH     |  y=14
| WATER                                                              |  y=26
| GRAPHICS  /  WATER & WORLD  /  WATER                               |  y=62
|                                   ═════                            |  y=74
|                                                                    |  y=92
|   Water colour, waves, and reflections.                            |  y=100  DESC slot (non-selectable)
|   SURFACE                                                          |  y=130  GROUP slot
|   Water effects                                               ON   |  y=160
|   Water style                                            Classic   |  y=190
| ▌ Water intensity                                           1.00   |  y=220  selected
|   Water depth fade                                          0.35   |  y=250
|   WAVES & REFLECTIONS                                              |  y=280  GROUP slot
|   Wave scale                                                1.00   |  y=310
|   Wave speed [RESTART]                                      1.00   |  y=340
|   Reflection strength                                       0.65   |  y=370
|   More ›                                                           |  y=400  More
| ────────────────────────────────────────────────────────────────── |  y=424 1px divider
|                          Back                       HELPER: FET_MIG |  y=430  Back + helper
+--------------------------------------------------------------------+
```

Slots 0–9 are the **10 content slots**, but slots 0 and 1 are the description and group header; only 7 rows are settings. Slots 10/11 are `More >` and `Back`. Group headers and description are non-selectable (`SKIP` action) and use secondary lavender; the selected row is a normal setting. `[RESTART]` is illustrative; if a section has no restart rows it does not appear. A literal 10 setting rows + desc + header + More + Back page is 14 slots and is not implementable.

### Row-options page

```
+--------------------------------------------------------------------+
| GRAND THEFT AUTO · SAN ANDREAS REMASTERED           VI  LAUNCH     |  y=14
| SETTING OPTIONS                                                    |  y=26
| GRAPHICS / WATER & WORLD / WATER / WATER INTENSITY                 |  y=62
|                                                    ══════════      |  y=74
|                                                                    |  y=92
| ▌ Reset to default (1.00)                                          |  y=100  action (selected)
|   Reset mode default (1.00)                                        |  y=130
|   Open advanced editor                                             |  y=160
|   Setting                                         waterIntensity   |  y=190  read-only info
|   Current                                                   1.00   |  y=220
|   Default                                                   1.00   |  y=250
|   Status                                     editable · modified   |  y=280
|   Restart                                           not required   |  y=310
|   Range                                             0.00 .. 2.00   |  y=340
|   Note                                                       ...   |  y=370
| ────────────────────────────────────────────────────────────────── |  y=424 1px divider
|                          Back                       HELPER: FET_MIG |  y=430  Back + helper
+--------------------------------------------------------------------+
```

Actions come first; info rows are muted and never get a bar. Long breadcrumbs truncate earlier segments with `...` rather than wrapping. The current builder already stops adding info at 11 items so Back fits (`menu_native.cpp:1314-1379`).

### Presets confirm (armed press-twice)

```
+--------------------------------------------------------------------+
| GRAND THEFT AUTO · SAN ANDREAS REMASTERED           VI  LAUNCH     |  y=14
| PRESET                                                             |  y=26
| GRAPHICS / SYSTEM / PRESETS / VANILLA+QOL                          |  y=62
|                        ════════════════════                        |  y=74
|                                                                    |  y=92
| █ Apply Vanilla+QoL [press again]                                  |  y=100  ARMED: solid cream bar, Night text
|   Press Apply again within 2 s to confirm                          |  y=130  warning (Peach)
|   Buildings                                                  PBR   |  y=160
|   Vehicles                                                   PBR   |  y=190
|   Colour filter                                           Modern   |  y=220
|   IV grade                                                   OFF   |  y=250
|   SSAO                                                        ON   |  y=280
|   VCS trails                                                 OFF   |  y=310
|   Restart                              not required (live apply)   |  y=340
|   Open advanced editor                                             |  y=370
| ────────────────────────────────────────────────────────────────── |  y=424 1px divider
|                          Back                       HELPER: FET_MIG |  y=430  Back + helper
+--------------------------------------------------------------------+
```

First press arms; the Apply row flips to the solid cream bar and the warning row changes to `Press Apply again within 2 s to confirm` (existing `menu_native.cpp:3084-3116`). Second press applies. Selection change, Back or timeout disarms. No modal, no timer bar, no blink.

### Footer / help line (zoom)

```
       X=24        X=40                 X=320                 X=604  X=610
y=424  +--------------------------------------------------------------------+
       | ────────────────────────────────────────────────────────────────── |  1px divider, X=40..604
y=427  | NOTE: Water depth fades ...                       HELPER top (fade)  |  left note optional; helper
y=430  |                          [ Back ]                 FET_MIG / FEH_JMP   |  Back centered Y=430; helper right
y=438  |                                                    helper bottom      |  DisplayHelperText bottom H-10
y=448  +--------------------------------------------------------------------+
```

The footer is not a new bar/widget. Keep `DisplayHelperText(self,NULL)` as the last call; it draws the vanilla helper with its fade. The optional left note is `FONT_MENU 0.40/0.60`, secondary lavender, at X=40, bottom `H−10`. It ends before X=520, and before X=260 (≤ 24 chars) whenever Back sits at Y=430, so it cannot run into the centered Back label. If the left note is not implemented, the footer is just the divider + vanilla helper. Never put text in `y>427, x>520` except the helper (`native-menu-art-direction.md:121-123`).

## Do / Don't

| Do | Don't |
|---|---|
| Use one near-black night ground (`#0D0C1A`) and let cream/lavender carry text. | Wash the page in the sunset gradient or put body text in ramp colours. |
| Keep cream/lavender contrast high; use pastel accents only for markers and short rails. | Use pink on coral, amber on cream, or any colour-only state. |
| Keep one selection treatment: wide translucent cream bar + 3 px sunset rail. | Mix bar, arrow, checkbox, outline and glow on the same page. |
| Use solid cream `VI-selected-solid` only for press-twice confirm; flip text to night. | Use solid cream for ordinary focus or add blink/pulse to the armed state. |
| Keep Pricedown for page titles and the bundle mark; keep `FONT_MENU` for rows/values. | Use Pricedown for 18 px row labels or values; it is a display face. |
| Keep the 30 px row pitch, 26 px hover band, 12 slots, X=57 / 600 columns. | Re-space rows to 28/32 px or move values; hover and pagination are calibrated to this grid. |
| Count group headers and descriptions as slots; show 8 settings + desc + header when both are present. | Draw 10 setting rows plus desc/header plus More/Back on a 12-slot table. |
| Keep `More >` at Y=400 and `Back` at Y=430 (or next slot) and centered. | Hide, move, or right-align Back; add a value to a centered row. |
| Keep helper text vanilla at X=610, bottom `H−10`; add the left note inside X<520 (or X<260 when Back is at Y=430). | Put a custom help bar/box over the footer band or replace helper semantics. |
| Keep motion 90–140 ms, ease-out, non-blocking; snap on page change/reduced motion. | Use bounce, parallax, shimmer, slide >4 px, or input-blocking page transitions. |
| Keep the tab strip read-only; navigation stays rows. | Add L1/R1 tab cycling or clickable tabs in the art pass. |
| Use the bundle lockup only in the shell; keep page/row copy neutral and content-owned. | Add any external product name, third-party terminology, or third-party logo to drawn strings. |
| Use square bars/lines from `DrawRect`; defer rounded pills and blur. | Promise rounded pills, gradient text, live blurred scene or icon atlas in v1. |

## Feasibility ranking

Tier S = cheap (pure draw/string/geometry, no new subsystem); A = medium (a small helper/animation state, or one prebuilt display atlas); B = costly (a texture/backbuffer/input-paradigm build with device-loss or ownership risk; defer). Effort figures are rough design estimates `[inferred]`.

| Rank | Change | Tier | Effort | Risk / note |
|---|---|---|---|---|
| 1 | Palette tokens: night/panel/cream/lavender/state accents; row edge 0; selected colour; footer colours | S | 0.5–1 day | No new draw calls; keep `m_bMapLoaded` gate and CFont restore. |
| 2 | Typography scale: `FONT_PRICEDOWN` titles/bundle mark; FONT_MENU rows/values; group headers/desc/eyebrow sizes | S | 0.5–1 day | Pricedown lowercase coverage and title width need a runtime screenshot; use ASCII/ellipsis. |
| 3 | Grid + bar: `DrawRect` selection bar X=36..604, 3 px rail, 1 px dividers, footer divider; retire page arrow, keep screen-27 arrow | S | 1 day | `DrawRect` address/state must be confirmed in-game; bar lives inside 26 px hover band. |
| 4 | State styling: normal / selected / armed solid / `[RO]` / `[LOCKED]` / `[RESTART]` / `[GATED]` / `[MODIFIED]` | S | 1 day | Copy normalisation or token mapping; never colour-only; row-options info muted. |
| 5 | Top keyline (6 rects) + optional `VI` mark + active tab underline | S | 0.5 day | Ensure keyline does not fight the title safe area; mark optional. |
| 6 | 24-band night gradient + subtle sunset wash (36 rects max) | A | 1 day | Draw-call/perf check at 640×448 and 1080p; keep wash ≤16% alpha. |
| 7 | Read-only breadcrumb/tab strip (3 segments max) | A | 1 day | Needs crumb split/truncation; no input change; hide on narrow/overflow. |
| 8 | Motion: selection slide 140 ms, page-in 120 ms, armed fill 90 ms; clocks written in input hook | A | 1–2 days | Respect no-writes-in-draw; snap on rebuild/page change; test wrap and alt-tab. |
| 9 | Footer left note (selected row note/reason; width-capped to X<520, or X<260 when Back is at Y=430) | A | 1 day | Requires note lookup for selected row; keep helper untouched; avoid the centered Back label. |
| 10 | Per-glyph tracking for eyebrow/title (1.2 px) | A | 1 day | Extra `GetStringWidth` calls; only if screenshot shows cramped caps. |
| 11 | Six pixel-grid icons from rect quads (root hub only) | A | 1–2 days | Art review first; 6 icons × up to 6 rects; no texture; label X shifts to 68. |
| 12 | Custom bitmap display font (Latin subset; eyebrow / bundle mark / page title only) via prebuilt D3D9/RwTexture atlas | A | 3–4 days | Only if Pricedown reads too "SA"; new texture ownership, device-loss rebuild, atlas metrics. Not needed for v1 because Pricedown is the GTA VI heritage face. |
| 13 | Rounded pill rows/tabs via 9-slice texture | B | 3+ days | New texture asset + device-loss rebuild; not needed for GTA VI bar look. |
| 14 | Per-row icon atlas (32×32, 6–8 glyphs) | B | 3+ days | Texture creation/ownership; revisit after v1 screenshots; use the v1.5 rect-glyph fallback until then. |
| 15 | Full custom UI font / localized atlas | B | 5+ days | Font licensing, atlas metrics, localization, device loss; v1 uses Pricedown + FONT_MENU. |
| 16 | Gradient title fill (sunset inside letters) | B | 3+ days | Needs glyph masks or texture; solid cream + keyline is safer. |
| 17 | Blurred glass snapshot / live scene behind the menu | B | 5+ days | Needs earlier hook/backbuffer copy/blur + state/device-loss handling; black fill already happened. |
| 18 | Interactive L1/R1 tab row | B | 3+ days | Changes the input paradigm; conflicts with L/R row stepping; out of scope. |

## Sources

**Official / primary (Rockstar)**

- S1. [Grand Theft Auto VI — official site](https://www.rockstargames.com/VI) — "Now Available", "Welcome to Leonida", "Vice City, USA", launch trailer. `[verified]` (direct fetch 2026-12-25)
- S2. [Grand Theft Auto VI — Media](https://www.rockstargames.com/VI/media) — 138 screenshots, Vintage Vice City Pack, artwork/wallpapers. `[verified]` (search-result description)
- S3. [How to change Grand Theft Auto VI settings — Rockstar Support](https://support.rockstargames.com/articles/4jUHNdP22SmaKSF8DWqhXC/how-to-change-grand-theft-auto-vi-settings) — Settings categories: Control Scheme, Controller, Gameplay, Display, UI, Camera, Audio, Account. `[inferred]` (official support; direct fetch timed out, claim from search-result excerpt)
- S4. [Grand Theft Auto VI Accessibility Features — Rockstar Support](https://support.rockstargames.com/articles/5g5CmDTne3WcpK7nsWsMR8/grand-theft-auto-vi-accessibility-features) — colorblind modes, text size adjustments, HUD size/visibility, subtitle options. `[inferred]` (official support; direct fetch timed out, claim from search-result excerpt)

**GTA VI visual identity / UI analysis**

- S5. [Creative Bloq — How GTA 6's interface kept the classic Pricedown font but still managed to feel modern](https://www.creativebloq.com/news/how-gta-6s-interface-kept-the-classic-pricedown-font-but-still-managed-to-feel-modern) — Pricedown retained, UI disappears on demand, in-hand phone, accessibility from the outset. `[inferred]` (secondary interview report; direct fetch)
- S6. [UX News — GTA 6 UI Breakdown](https://ux-news.com/gta-vi-ui-screenshots-navigation-feedback/) — pause menu pink outlined VI, icons, wide translucent bar, illustrated background; settings broad white highlight on dark panel. `[inferred]` (secondary; captures not independently verified)
- S7. [ViceManual — GTA 6 settings](https://vicemanual.com/gta-6-settings) — tab walkthrough, 70 UI options in groups, Restore All / Restore Default at bottom. `[inferred]` (secondary; direct fetch)
- S8. [GTA 6 House — Settings](https://gta6.house/library/items/settings) — menu tabs, L1/R1 tab changes, settings categories. `[inferred]` (secondary; direct fetch)
- S9. [Machina — GTA 6 branding](https://wearemachina.com/insights/gta-6-branding) — official-site measured night `#0D0C1A` and light tokens, Art Deco typeface note, "darkest side of the sunniest place" brand line. `[inferred]` (secondary measurement; direct fetch)
- S10. [GTA VI Designs — GTA 6 color palette guide](https://gtavi-designs.com/blog/gta-6-color-palette-guide) — six-stop sunset ramp `#4C5FCA … #FFA948`, ground gradient `#1F1F38 → #0C0D1B`, contrast guidance. `[inferred]` (secondary measurement; direct fetch)
- S11. [FreeWebTools — GTA 6 logo PNG, colours (HEX)](https://www.freewebtools.com/gta-6/logo/) — alternate logo measurement `#395FCE → #5F40C0 → #973BC0 → #D232C0 → #FF8395 → #FF8C70 → #FF914D`, outline `#1E002E`. `[inferred]` (secondary measurement)
- S12. [The GTA Zone — GTA 6 cover art revealed](https://thegtazone.com/articles/gta-6-cover-art-revealed) — pastel pink, purple, teal and orange palette; palm silhouettes in the VI; June 2026 logo refresh. `[inferred]` (secondary)
- S13. [Shaheer Malik — GTA 6 website design teardown](https://www.shaheermalik.com/blog/gta-6-website-design-teardown) — dark navy launch page, one pink button, custom Art Deco titles, repeated section module. `[inferred]` (secondary measurement)
- S14. [Creative Bloq — Why I'm loving the new GTA 6 logo](https://www.creativebloq.com/news/gta-6-logo) — neon yellow/pink/purple gradient, palm-tree outlines. `[inferred]` (secondary)

**Peer menu conventions / accessibility / motion**

- S15. [iABDI — Navigation UX: Cyberpunk 2077](https://www.iabdi.com/designblog/2022/6/7/cyberpunk-2077-ui-navigation) — tab navigation criticism when tabs shift position; keep tabs fixed. `[inferred]` (secondary)
- S16. [Curio — Cyberpunk 2077 UI design](https://designbycurio.com/learn/cyberpunk-2077-screen) — dark high-density panels, red/yellow/cyan signals, Rajdhani/Orbitron. `[inferred]` (secondary)
- S17. [Can I Play That — Forza Horizon 5 accessibility review](https://caniplaythat.com/2021/11/04/forza-horizon-5-accessibility-review-can-i-play-that) — increased menu text size, high-contrast option; motion blur in menus can be uncomfortable. `[inferred]` (secondary)
- S18. [Can I Play That — More accessibility features of Marvel's Spider-Man 2](https://caniplaythat.com/2023/09/28/more-accessibility-features-of-marvels-spider-man-2-revealed) — disable UI parallax; adjustable icon/prompt sizes. `[inferred]` (secondary)
- S19. [Can I Play That — Fortnite accessibility review](https://caniplaythat.com/2022/04/26/fortnite-accessibility-review-can-i-play-that) — top-screen tabs with L1/R1, subheadings/explanations, menu depth criticised. `[inferred]` (secondary)
- S20. [Xbox Accessibility Guideline 113 — UI focus handling](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-113-ui-focus-handling) — highly visible focus indicator that never disappears; redundant cues. `[verified]` (guideline; direct fetch)
- S21. [Xbox Accessibility Guideline 112 — UI navigation](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-112-ui-navigation) — consistent logical order, looping, prompt consistency. `[verified]` (guideline; direct fetch)
- S22. [h-idris — Game UI animation: motion that helps](https://h-idris.com/blog/game-ui-animation) — hover/button under 100 ms; small elements 150–200 ms; reduced-motion support. `[inferred]` (secondary)
- S23. [Abratabia — How to design game menus and navigation](https://abratabia.com/game-ui-design/game-menus.php) — 150–300 ms transition range, pause menus at faster end. `[inferred]` (secondary)
- S24. [W3C WAI — Understanding animation from interactions](https://w3c.org/WAI/WCAG22/Understanding/animation-from-interactions) — disabling non-essential interaction motion. `[verified]` (guideline)

**Repo anchors**

- R1. `src/core/menu_native.cpp:12` — no D3D9 hook; `:57-61` CFont state range; `:81-96` geometry; `:112-119` palette; `:225-238` page types; `:1090-1157` preset details; `:1225-1379` row options; `:2538-2628` desc/group slots; `:2865-2994` CFont save/restore + draw helpers; `:3049-3229` page draw; `:3333-3387` screen table build.
- R2. `docs/reports/native-menu-art-direction.md:16-39` backdrop and no-fade path; `:41-54` 25 sprite slots; `:56-99` drawing conventions/timing; `:100-124` proposal + avoid list; `:125-151` checklist/gaps.
- R3. `docs/reports/native-menu-vanilla-conventions.md:24-66` DrawStandardMenus/input/switch/colour contract; `:68-104` 32-row match checklist.
- R4. `docs/reports/menu-benchmark-research.md:142-167` 24 ranked principles; `:199-216` anti-patterns.
- R5. `docs/plans/native-menu-perfection-plan.md:305-338` ch 5 vanilla art contract; `:783-834` ch 14 visual contract v1.1; `:1450-1516` ch 26 headers/desc/pills; `:2971-3011` ch 70 visual acceptance; `:350-353` hooks; `:203` slot-4 invariants.
- R6. `docs/reports/native-menu-debrand.md:13-23` de-branded titles; `:25-81` neutral row copy; `:83-96` survivors.
- R7. `docs/reports/native-menu-a16-art.md` — `+` glyph fallback proof, CFont snapshot, static art pass (runtime screenshots deferred).

**Source-health notes:** Rockstar Support S3/S4 direct fetches timed out on 2026-12-25; their claims are limited to the search-result excerpts and are tagged `[inferred]`. GTA VI screenshot descriptions in S6/S7/S8 are secondary and not independently verified; the spec uses them as directional cues, not pixel measurements. S10/S11 give different logo-ramp measurements; the spec picks one six-stop UI ramp and notes the alternate. No official Rockstar UI token sheet or font file is published in the sources reviewed.

Fix type: docs | Duration: 2026-12-25T17:30:28Z-2026-12-25T17:35:44Z | Files: docs/reports/gta6-menu-visual-research.md
