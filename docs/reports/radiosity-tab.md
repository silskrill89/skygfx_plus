# Radiosity tab + clickable tab strip

Scope: ImGui settings menu only (`src/core/menu_sections.cpp`). Two deliverables:
(1) make the top tab strip clickable with the mouse without touching Q/E/controller
behaviour, (2) a dedicated Radiosity pane with a **GTA V (RAGE)** preset button on top
of the existing, already-grouped radiosity rows. No INI writes, no shader edits, no
build/taskkill, no `E:\games` writes (the game INI was READ once for the key audit).

---

## 1. Clickable tabs

### 1.1 Tab bar file:line (before / after)

| What | Before | After |
|------|--------|-------|
| Tab strip draw fn `ImGuiMenu_DrawTabs` | `src/core/menu_sections.cpp:1340-1387` | `src/core/menu_sections.cpp:1395-1453` |
| Tab `Selectable` (the hit box) | `menu_sections.cpp:1358` — `ImGui::Selectable(id, active, ImGuiSelectableFlags_None, ImVec2(0.0f, 26.0f))` | `menu_sections.cpp:1424` — `ImGui::Selectable(id, active, ImGuiSelectableFlags_None, sz)` with `sz = (CalcTextSize(nm) > 1 ? w : 1, 26)` built at `:1421-1422` |
| Q/E + L1/R1 hint tooltip | `menu_sections.cpp:1366` — `"Switch tab: Q / E or L1 / R1"` | `menu_sections.cpp:1432` — `"Switch tab: click a tab, or Q / E or L1 / R1"` (text only) |
| Active-tab accent underline (3 segments) | `menu_sections.cpp:1368-1380` | `menu_sections.cpp:1434-1447` — same code, now anchored to the per-tab rect |
| Tab cycling `ImGuiMenu_TabCycle` | `menu_sections.cpp:1394` | `menu_sections.cpp:1460` — **byte-identical, untouched** |
| Q/E + pad polling `ImGuiMenu_PollTabInput` | `src/core/debugmenu_ui.cpp:1313-1352` | untouched (not in lane write scope) |
| Tab-strip call site | `debugmenu_ui.cpp:1458` | untouched |

### 1.2 Root cause (why clicking "did nothing")

`ImGui::Selectable()` with `size.x == 0` does **not** mean "fit the label" — it means
"fill the remaining work rect" (verified in the exact ImGui the project compiles,
`E:\SDKs\imgui-master\imgui_widgets.cpp:7355-7376`, v1.92.9):

```cpp
if (size_arg.x == 0.0f || (flags & ImGuiSelectableFlags_SpanAvailWidth))
    size.x = ImMax(label_size.x, max_x - min_x);   // max_x = window->WorkRect.Max.x
```

So every tab's hit rect ran from its own label to the **right edge of the window**.
Rects were submitted left-to-right and `ItemHoverable` lets the first claim win
(`imgui.cpp:4972` — `g.HoveredId != 0 && g.HoveredId != id` → later items bail), so
**tab 0 (DISPLAY) owned hover/click for the entire strip**:

* clicking any tab pressed tab 0 → from the default DISPLAY tab the clicks looked like
  a no-op; from any other tab it snapped back to DISPLAY;
* the hover tooltip `"Switch tab: Q / E or L1 / R1"` fired from tab 0's oversized rect,
  i.e. *everywhere* on the strip — which is exactly the "only Q/E works" symptom;
* the active tab's highlight/underline used `GetItemRectMax()` = window right edge, so
  the accent bar stretched across the strip instead of under its label.

### 1.3 Fix

Give each tab an explicit label-width box (`menu_sections.cpp:1411-1422`):

* `w = ImGui::CalcTextSize(nm).x` — the *same* value `Selectable` computes internally for
  `label_size` (`nm` has no `##`, the id's `##imguitab_N` suffix is stripped by
  `FindRenderedTextEnd`), so `ItemSize` advances by exactly the same amount as before:
  **row layout is unchanged** (4 px `ItemSpacing` gaps, same fonts, same
  `activeCol`/`idleCol` text colours at `:1407-1408`, same 3-segment underline);
* `w > 1` guard so a degenerate/empty label can never fall back to the spanning box;
* `Selectable`'s half-item-spacing pad extends each rect 2 px per side, so neighbouring
  tabs **touch at the gap midpoint and never overlap** — one hit target per tab, hover
  highlight and underline now hug the label;
* standard `ImGui::Selectable` click semantics (press on the tab, release inside it) —
  no drag/capture quirks, no `InvisibleButton`/`AllowOverlap` games.

Q/E and controller behaviour is byte-identical: `ImGuiMenu_TabCycle`,
`ImGuiMenu_PollTabInput` and the click handler body
(`:1425-1430`, same `s_imGuiTabSel` clamp + `ImGuiTab_ApplyMember`) were not modified.

Visual delta vs before: the active/hover highlight and the accent underline are now
per-tab (before they spanned to the window edge via the oversized rect). Colours, fonts
and underline geometry (`rmin.x+6 … rmax.x-6`, 3 segments 255/178/198 → 255/140/112 →
255/145/77) are unchanged.

---

## 2. Dedicated Radiosity tab

### 2.1 Audit — the pane already existed and already groups every radiosity row

The settings menu's "tabs" are `MenuSection`s (`menu_sections.cpp:84-201`); **Radiosity
is section index 15**, category `GRAPHICS` (`menu_core.cpp:681`, category table
`menu_core.cpp:694` = `{ 7, 8, 9, 15, 16, 17, 13 }`), row body `menu_settings.cpp:667-697`
(`G("Radiosity", "Radiosity")`). Inventory of every radiosity-related key:

| INI key | Row (tab / group) | Location |
|---------|-------------------|----------|
| `radiosityType` (menu-local style combo, not persisted) | Radiosity / Radiosity | `menu_settings.cpp:673` |
| `doRadiosity` | Radiosity / Radiosity | `menu_settings.cpp:681` |
| `radiosityEnable` | Radiosity / Radiosity | `menu_settings.cpp:683` |
| `radiosity` | Radiosity / Radiosity | `menu_settings.cpp:686` |
| `radiosityFilterPasses` | Radiosity / Radiosity | `menu_settings.cpp:688` |
| `radiosityRenderPasses` | Radiosity / Radiosity | `menu_settings.cpp:689` |
| `radiosityIntensity` | Radiosity / Radiosity | `menu_settings.cpp:690` |
| `radiosityAO` | Radiosity / Radiosity | `menu_settings.cpp:691` |
| `radiosityAOStrength` | Radiosity / Radiosity | `menu_settings.cpp:693` |
| `rageRadiosity` (RK_NONE note) | Radiosity / Radiosity | `menu_settings.cpp:695` |
| `doRadiosity` **mirror** | Main / Effects (switchboard) | `menu_settings.cpp:171` |
| `radiosityEnable` **mirror** | Main / Effects (switchboard) | `menu_settings.cpp:172` |

Cross-checks:

* game INI (`E:\games\gtasa_skygfx_plus\skygfx.ini`, READ-ONLY) contains exactly those
  persisted keys — lines 116, 237-243 (`doRadiosity`, `radiosity`, `radiosityAO`,
  `radiosityAOStrength`, `radiosityEnable`, `radiosityFilterPasses`, `radiosityIntensity`,
  `radiosityRenderPasses`); no other `rad*` key exists;
* `[RadComp]` is only a dbglog tag (`src/render/postfx_radiosity.cpp:441,552,568`) —
  no INI section, no keys;
* all 8 persisted keys have reset defaults (`menu_core.cpp:83-85` `kKeyDefaults`);
* the 26 audit backfill rows (`menu_sections.cpp:513-611`) contain **no** radiosity key;
* no radiosity row exists on any other tab besides the two intentional Main mirrors.

**Rows moved: none.** The dedicated pane was already the single home for the family;
moving the Main mirrors would break the switchboard pattern every other effect follows
(SSAO/SMAA/god rays/… all keep a master switch in Main > Effects), i.e. it would make
Main incoherent rather than remove orphans. Nothing was orphaned before, nothing is now.

### 2.2 What was added

* `menu_sections.cpp:82` — forward decl `DrawRadiosityPane`;
* `menu_sections.cpp:136-138` — Radiosity section now binds the custom pane:
  `EF_RADIOSITY, DrawRadiosityPane` (was `NULL`), description updated to
  *"GTA V (RAGE) preset button, style, passes, intensity and the AO-gated indirect."*;
* `menu_sections.cpp:634-654` — `DrawSectionPaneHead()` extracted from
  `DrawSectionPane` (glass title + ON/OFF pill + accent + off-hint + description) so the
  custom pane renders the identical header; `DrawSectionPane` (`:658-669`) is unchanged
  behaviourally;
* `menu_sections.cpp:679-716` — **`DrawRadiosityPane`**: shared head, then the
  **`GTA V (RAGE)` button** (`:688`) + hover tooltip (`:701-705`), accent separator, then
  the same `DrawRowsForTab("Radiosity")` + `DrawBackfillForTab("Radiosity")` child as the
  generic pane. The button sits **above** the scrollable row child, so it is always
  visible at the top of the tab; every parameter below stays an individually editable row.

Button behaviour:

* locates the `"RAGE (GTA V)"` entry of the style profile **by name** in `s_radTypeNames`
  (a table reorder cannot misbind), sets `s_radChoice.active`, then calls the existing
  `RadiosityTypeRowEdit()` (`menu_presets.cpp:671`, declared `menu_internal.h:257`) —
  the same audited path the "Radiosity style" combo uses: writes the 8 Config fields
  (`RadiosityWriteValues`, `menu_presets.cpp:610-622`) and `resetValues()`
  (`main_config.cpp:100` — pushes config → engine cached copies only);
* **no INI write anywhere** — persistence stays with the existing footer Save bar;
* the style combo in the same pane flips to "RAGE (GTA V)" (values match the preset row),
  so the button and the combo can never disagree; editing any slider afterwards flips
  the combo to "Custom" exactly as today (PresetChoice), i.e. the user can push further
  from the baseline;
* tooltip states the contract: *starting point, CLICKING OVERWRITES the values below,
  tune afterwards, Save persists*.

---

## 3. RAGE / GTA V radiosity research summary

Sources (in citation order):

1. **`docs/reports/rage-radiosity.md`** (in-repo, 601 lines, anchored to the actual
   GTA V RAGE source drop `E:/dev(dave)/releases/GTASource/rage/GTAV Source`) — the
   authoritative term-by-term study used for the mapping.
2. **`docs/plans/radiosity-rollout.md`** — the landed RAGE-SS rollout spec (type table,
   RAGE-SS = shader path + multi-iteration accumulation + solid-angle mask + AO gate).
3. Adrian Courrèges, *GTA V – Graphics Study* —
   https://www.adriancourreges.com/blog/2015/11/02/gta-v-graphics-study/
   (deferred pipeline; **half-res SSAO with 2-pass depth-aware blur**; irradiance
   G-buffer channel; **bloom downscaled/blurred to 1/16 then re-upscaled** — i.e. GTA V's
   indirect/low-frequency energy is explicitly low-res and soft).
4. *Timecycle and post effects* (gta5-under-the-hood) —
   https://raw.githubusercontent.com/Goodvibes74/gta5-under-the-hood/main/docs/rendering/timecycle-and-post-effects.md
   (Verified extraction: 423 timecycle variables incl. `ssao_inten` in 391 modifiers,
   natural/artificial ambient multipliers in 517/520 modifiers — GTA V's runtime
   "indirect" is ambient × occlusion, per-place/time, no per-frame bounce pass).
5. *Radiosity (computer graphics)*, Wikipedia —
   https://en.wikipedia.org/wiki/Radiosity_(computer_graphics)
   (background: radiosity = low-frequency, view-independent, energy-accumulating
   bounce — no sharp specular bounce; the look we are copying).
6. *Engine Work: Global Illumination with Irradiance Probes* —
   https://monter.handmade.network/blogs/p/7288-engine_work__global_illumination_with_irradiance_probes
   (probe-GI character: low-resolution, smooth, colour-bleeding but blurry).

Findings that drive the preset:

* **GTA V has no runtime radiosity pass** — a full-tree grep of the RAGE source hits
  only the *deprecated offline PRT bake tools*; nothing in `shader_source/PostFX`,
  `Lighting`, `Deferred` or `renderer/` is named radiosity (rage-radiosity.md §1).
* **RAGE's radiosity is an offline progressive lightmap bake**: `Iterate(16)` multi-bounce
  (`computeprt.cpp:248-253`), per-texel 128×128 hemisphere render (`progressrad.h:46`),
  solid-angle weight `w = Δθ·cos θ` (`progressrad.cpp:392-456`). Result: **soft,
  low-frequency, accumulating bounce with no sharp highlight** — the exact look asked for.
* **Runtime indirect in GTA V = SSAO/HBAO + hemispheric ambient + reflection probes +
  baked per-instance AO modulating ambient** (rage-radiosity.md §2.4, §7.3; Courrèges;
  timecycle doc) — indirect is *gated by occlusion* and *low-frequency*, never a crisp
  second bounce.
* Our sanctioned runtime analogue is the landed **RAGE-SS path**
  (`src/render/postfx_radiosity.cpp`): multi-iteration accumulation
  (`radiosityRenderPasses`, ≤ `kRadiosityMaxIterations = 4`, geometric `kRadiosityFalloff
  = 0.5`, weights normalised to sum 1), solid-angle blur mask
  (`kRadiosityMaskStrength = 1.0`, engaged only when iterations > 1), AO gate
  (`radiosityAO` / `radiosityAOStrength`, `postfx_radiosity.cpp:297-346`) — i.e. ranks
  1/2/4 of rage-radiosity.md §6, all SM3.0-safe, already in tree.

---

## 4. Preset parameter table

The button stages the `RAD_PRESET_RAGE` row of the style profile
(`menu_presets.cpp:574`) — the RAGE-SS baseline. Each value + rationale:

| Param | RAGE value | Rationale (research → our knob) |
|-------|-----------|--------------------------------|
| `doRadiosity` (pre-lighting half) | **1 (on)** | GTA V's indirect terms (ambient × AO, probes) are always in the shipping look — there is no "off" state to copy. |
| `radiosityEnable` (post composite gate) | **1 (on)** | Same: the post half must run or the RAGE-SS composite never reaches the frame. |
| `radiosity` (path) | **1 = Shader** | RAGE's model is a modern multi-pass GPU low-pass + accumulation (bloom pyramid / bake analogue); only the shader path implements RAGE-SS (iteration loop, solid-angle mask, AO gate). The PS2 fixed-function path cannot express it. |
| `radiosityFilterPasses` | **2** | Low-frequency character: each pass doubles the box-blur radius (`params[2] = (1<<n) * drawW/640`, `postfx_radiosity.cpp:291`), so 2 passes already smear the highlight field to probe/bake scale (GTA V's own indirect is half-res SSAO + 1/16 bloom pyramid — Courrèges). Parser default; push 3–4 to go even softer/blurrier. |
| `radiosityRenderPasses` | **4** | RAGE bakes `Iterate(16)` progressive bounces; our sanctioned runtime stand-in is the normalised geometric accumulation loop capped at `kRadiosityMaxIterations = 4` with falloff 0.5 — 4 stages = soft multi-bounce energy falloff, **no sharp single bounce** (postfx_radiosity.cpp:257-286). Also mirrors GTA V's 4-level (1/2…1/16) pyramid depth. |
| `radiosityIntensity` | **35** (0x23) | RAGE/GTA V bounce is a *subtle* lift over direct light (timecycle ambient multipliers are gentle, indirect is a tint not a glow). 35/255 ≈ 0.14 max additive per frame keeps the composite bounded (`addMax = intensity/255`) and the colour bleed understated — users can push it up for more. Parser default. |
| `radiosityAO` | **1 (on)** | GTA V gates indirect by occlusion everywhere (SSAO `pow(ao, strength)`, baked per-instance AO multiplying ambient in the megashader — rage-radiosity.md §2.4/§7.3). AO-gated indirect kills the glow-in-crevices artefact, the main thing that reads "not RAGE". |
| `radiosityAOStrength` | **0.5** | Middle of [0..1]: attenuate indirect in occlusion like GTA V's ambient×AO modulation without fully blacking crevices (RAGE *modulates*, it does not switch off). Parser default; 1.0 = full AO multiply, 0 = exact old output. |

Net look: shader path, 4 soft accumulation passes, wide low-pass, subtle intensity,
occlusion-gated — "copy the RAGE part" as a **starting point**; every row below the
button stays an editable slider, and edits flip the style combo to *Custom* exactly as
before.

---

## 5. Validation

`cl /Zs` (VS2022 x86, vcxproj include set, `%TEMP%\opencode\zs_check.bat`):

```
=== NEGATIVE CONTROL (expect errors) ===
src\render\_zs_probe.cpp(1): fatal error C1075: '{': no matching token found
control_exit=2
=== src\core\menu_sections.cpp ===
C:\Dev\shaisse_hub\skygfx_plus\src\skygfx.h(2): warning C4005: '_CRT_SECURE_NO_WARNINGS': macro redefinition
C:\Dev\shaisse_hub\skygfx_plus\src\skygfx.h(2): note: '_CRT_SECURE_NO_WARNINGS' previously declared on the command line
exit=0
```

Exit 0, only the pre-existing C4005 warning (negative control fails as required, so the
harness is live). Edited file: `src/core/menu_sections.cpp` only — `menu_settings.cpp`
and `menu_core.cpp` needed no changes (rows already grouped).

`python tools/fast_build.py --check-shaders`:

```
  PASS: VehiclePBR_Modern.hlsl [main_rubber]
  ...
  113 passed, 0 failed
    (3.11s)
  All shaders valid
```

113/0 — no shader touched, as expected. No `--fastest` build, no taskkill, no
`E:\games` writes (INI read-only), no INI write from code, no `main_config.cpp` edit.

---

## 6. Files changed

| File | Change |
|------|--------|
| `src/core/menu_sections.cpp` | tab strip per-tab hit boxes + tooltip text; `DrawSectionPaneHead` extraction; `DrawRadiosityPane` (GTA V (RAGE) button); Radiosity section `drawFn` + desc; forward decl |
| `docs/reports/radiosity-tab.md` | this report |

Untouched on purpose: `src/core/menu_core.cpp`, `src/core/menu_settings.cpp`,
`src/core/menu_presets.cpp` (preset table/`RadiosityTypeRowEdit` reused, not edited),
`src/core/debugmenu_ui.cpp` (Q/E + L1/R1 polling), `src/core/main_config.cpp`,
`src/render/*` (no setter needed — the preset writes Config fields that already exist),
all shaders/INI files.

Fix type: clickable tabs + dedicated radiosity tab w/ RAGE preset | Duration: 2026-12-27T22:52:00Z-2026-12-27T23:22:00Z | Files: src/core/menu_sections.cpp, docs/reports/radiosity-tab.md
