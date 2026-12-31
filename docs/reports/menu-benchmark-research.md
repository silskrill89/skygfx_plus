# Menu benchmark research — inspiration for SkyGFX+ native SA-styled settings pages

Status: docs-only research report. Lane: doc-writer. No code edits, no build.
Snapshot: 2026-12-25 UTC. Scope: `docs/reports/menu-benchmark-research.md` only.
Grounding for "which SkyGFX+ page": `docs/reports/native-menu-page-map.md` (root / Quick 20 keys / 7 categories / 28 sections / 12-slot pagination),
`docs/reports/native-menu-polish.md`, `docs/reports/native-menu-feature-parity.md` (363 rows, 318 unique INI keys, restart set, override/gating), `docs/reports/native-settings-menu-plan.md`.

## 0. TL;DR

- The strongest mod-menu pattern is **Quick page first, full tree behind it, search only in the power editor**: SkyGFX+'s native root already has the right shape; give "Quick" and "Presets" the most polish.
- **Presets must be rows with an explicit Custom state**, and applying one should be deliberate (press-twice / confirm) while any manual edit must flip to Custom.
- **Every row needs a default and a reset path**; section reset and Reset All need confirmation. RTX Remix, Fusion Fix and SkyUI MCM all do scoped reset; SkyGFX+ has defaults in the registry but no native reset action yet.
- **Tell the truth about state**: restart-required, overridden/blocked, inactive reason, effective value, "(overridden)" marker. RTX Remix's layered-settings reporting is the best model; SkyGFX+ already computes much of this in `menu_rows.cpp` / `menu_settings.cpp`.
- The native SA menu's hard limits (12 slots = 10/11 rows + `More >` + `Back`, vanilla helper text from action IDs, no free text search) are features to design around, not obstacles to fight: Fusion Fix proves native pages can carry preset rows, per-plugin reset, a description footer, and restart notices.

## 1. Method and source health

Researched via web search and page fetches on 2026-12-25; primary sources preferred (project READMEs/wikis, official support pages, PCGamingWiki, GitHub sources). All URLs are collected in §7.
Tried and unusable: Rockstar's GTA V support settings page timed out; `gamebrew.org` DE page returned 404/redirect block; NVIDIA Omniverse RTX Remix HTML redirected to `llms.txt` (used the GitHub RTX Remix Minecraft `SETTINGS.md` and GitHub wiki instead); `modding.wiki` Community Shaders page returned boilerplate; Polygon RDR2 guide redirect was blocked. None of these are cited as evidence below.

## 2. Benchmark by system

### 2.1 Skyrim modding UI

**Community Shaders** (ImGui overlay, `END` opens in-game; feature list sorted alphabetically, filterable by search; features grouped under collapsible categories; advanced settings split into tabs incl. a Developer tab; "simple mode" quality presets; a disabled-at-boot feature shows "Enable the feature above to access its configuration options"; PRs add tooltips for disabled elements, anchored reset-settings button, theme/font settings, controller-friendly exit; config saved to JSON on disk).
Sources: [Nexus mod page](https://nexusmods.com/skyrimspecialedition/mods/86492), [FeatureListRenderer.cpp](https://github.com/community-shaders/skyrim-community-shaders/blob/f12a995e286d62c09516b83db044d50dcd97b415/src/Menu/FeatureListRenderer.cpp), [simple-mode commit](https://github.com/community-shaders/skyrim-community-shaders/commit/374f132f91052aa09659c3bb93e421244fbf463f), [tabs+PBR search PR #1599](https://github.com/community-shaders/skyrim-community-shaders/pull/1599), [disabled elements PR](https://github.com/community-shaders/skyrim-community-shaders/pull/1503), [layout PR #1178](https://github.com/community-shaders/skyrim-community-shaders/pull/1178/files/f3e0e6169f1099210d464e7542dc678ddef8f7ea).
- Strengths: searchable flat feature list; presets before parameters; disabled features explain why they cannot be edited; live tuning; explicit Save/JSON persistence.
- Weaknesses: ImGui look is not the game's UI; huge parameter count needs search; developer tabs leak into end-user menu.
- Adopt: feature search and active-first ordering in the overlay; disabled rows keep a visible reason; quality presets as a first-class concept.

**SkyUI MCM** (pages per mod; option types: empty, header, text, toggle, slider, menu, color, keymap, input; sliders are dialog-based with default, range and interval; menu dialogs hold up to 128 entries; keymap capture reports conflicting control and name; `OnOptionHighlight` supplies per-row description; `OnOptionDefault` provides per-row default).
Sources: [MCM Option Types](https://github.com/schlangster/skyui/wiki/MCM-Option-Types), [SkyUI docs](https://nexusmods.com/skyrimspecialedition/mods/12604?tab=docs), [MCM Helper menu layout](https://github.com/Exit-9B/MCM-Helper/wiki/Menu-Layout).
- Strengths: small, consistent widget vocabulary; defaults per row; descriptions on highlight; conflict checking on keybinds; controller-first navigation.
- Weaknesses: one page per mod sprawls at scale; no global search; no native presets; dialog-per-value slows exploration.
- Adopt: per-row default and description; key capture that reports conflicts; header rows to group long pages.

### 2.2 Overlay menus

**ReShade** (Home tab: preset bar at top for load/save/create/rename; search field filters shaders; sort buttons move active shaders to top; shader list with checkboxes; "Edit global preprocessor definitions"; parameters appear only for enabled shaders and update live; Reload recompiles; Performance Mode; Settings tab holds overlay key, effect toggle key, reload key and input blocking; separate Log, API depth and Statistics tabs; preset = enabled techniques + order + parameters).
Sources: [Marty's Mods Guides — Home](https://guides.martysmods.com/reshade/gui/home), [ReShade Guide GUI](https://github.com/martymcmodding/ReShade-Guide/wiki/GUI), [XModBox ReShade guide](https://xmodbox.com/en/guide/advanced/reshade-overlay), [ReShade runtime_gui.cpp](https://raw.githubusercontent.com/crosire/reshade/main/source/runtime_gui.cpp).
- Strengths: search + active-first sort; progressive disclosure (parameters only for enabled effects); persistent preset bar; log tab for failures; startup banner teaches the overlay key.
- Weaknesses: long flat shader list; many knobs are technical; edits only persist when the preset is saved; no descriptions.
- Adopt: persistent preset/save/reload strip; enabled-only parameter views; keep diagnostics in a separate tab.

**ENB** (in-game editor of `enbseries.ini` via `Shift+Enter`; `Shift+F12` global effect toggle; `[INPUT]` config maps keys to individual feature toggles).
Sources: [enbdev INPUT docs](http://enbdev.com/doc_input_en.htm), [STEP ENB INI guide](https://wiki.step-project.com/Guide:ENBseries_INI/Global), [enbdev Skyrim editor note](http://enbdev.com/doc_skyrim_presetconvertion_en.htm).
- Strengths: full config surface editable live; per-feature hotkeys; INI stays shareable.
- Weaknesses: UI is an INI tree; no search/reset/descriptions; key collisions; a setting's impact is opaque.
- Adopt: live editing and a global look toggle; do not copy the INI-tree UI.

**Special K** (`Ctrl+Shift+Backspace` control panel; tabs including Settings; extensive advanced configuration documented on its wiki; overlay/OSD controls).
Sources: [Special K wiki — Tools](https://wiki.special-k.info/specialk/tools), [Special K wiki — Configuration](https://wiki.special-k.info/specialk/files), [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Special_K).
- Strengths: deep control for power users; documented options.
- Weaknesses: aimed at renderer developers, not players; heavy documentation dependency.
- Adopt: keep this class of options in SkyGFX+'s overlay/Advanced, never in the native player flow.

**RTX Remix** (`Alt+X`; User Graphics Settings landing page with a Developer Settings button; the Minecraft integration adds its own pages: Performance, Lighting, Image & Exposure, Materials; tooltips mark changed values "(overridden)"; expensive controls apply when leaving the page; each page has Reset to Defaults with confirmation and landing has Reset All; layered settings report options as "blocked" and offer to unblock; config file records only values differing from default, is versioned, and out-of-range/unknown entries are skipped and logged; benchmark runs uncapped).
Source: [NVIDIA RTX Remix Minecraft SETTINGS.md](https://github.com/NVIDIAGameWorks/rtx-remix-minecraft/blob/main/docs/SETTINGS.md); see also [RTX Remix runtime user guide](https://github.com/NVIDIAGameWorks/rtx-remix/wiki/Runtime-User-Guide/e1fcb1dd34d7caa4df2f233d5002b5c7cf32359a).
- Strengths: two-tier user/developer separation; override and blocked reporting; scoped reset with confirmation; deferred apply for terrain rebuilds; honest restart advice; diff-only config; input is captured by the Remix menu.
- Weaknesses: developer menu can confuse layering; deferred apply needs an explicit "pending" cue; some runtime values need a restart to release.
- Adopt: override marker on changed rows; batch/deferred apply for expensive settings with a notice; scoped reset + reset all + confirm; ownership/blocked reporting.

### 2.3 Rockstar menus

**GTA V** (Pause > Settings tabs; PS5 deep dive lists Controls, Audio, Camera, Display, Notifications, Rockstar Editor, Motion Sensor; PC adds Keyboard/Mouse, Graphics and Advanced Graphics; Display carries graphics mode, HUD, subtitles, DoF, kill effects, measurement system).
Sources: [Can I Play That — GTA V menu deep dive](https://caniplaythat.com/2022/03/16/gta-v-accessibility-menu-deep-dive-ps5/), [0resmon pause-menu docs](https://docs.0resmon.org/0resmon/0r-resources/0r-pausemenu/gameplay) (lists Gamepad, Keyboard/Mouse, Key Bindings, Audio, Camera, Display, Graphics, Advanced Graphics, Voice Chat, Rockstar Editor, Saving and...).
- Strengths: plain category names; platform-adaptive tabs; consistent row grammar; controller-first; settings reachable from pause and main menu.
- Weaknesses: Display mixes visuals, HUD and accessibility; long unsearchable lists; no per-row reset/default; sparse explanations.
- Adopt: category index first; one topic per page; keep the native row grammar.

**RDR2** (Settings categories Display, Graphics, Audio, Controls, Accessibility, plus Camera and Keyboard & Mouse; Advanced Graphics sub-page; long option lists). PCGamingWiki documents a wrong HDR "Paper White" tooltip.
Sources: [PCGamingWiki RDR2](https://www.pcgamingwiki.com/wiki/Red_Dead_Redemption_2), [Can I Play That RDR2](https://caniplaythat.com/2019/02/19/deaf-game-review-red-dead-redemption-2/).
- Strengths: Advanced sub-page separation; accessibility is its own category; consistent with GTA V.
- Weaknesses: option sprawl; tooltips are not guaranteed correct; no presets/quick view observed.
- Adopt: put access/QoL options in their own page; verify every tooltip against code.

**GTA SA classic / Definitive Edition / native extensions** (classic Options: Display Setup > Advanced has resolution, draw distance, frame limiter, Visual FX, Mip Mapping, AA, etc., plus Restore Defaults. Fusion Fix puts new rows in Options > Display Setup and Options > Advanced, and everything else in a new Options > Plugins list: each plugin gets a Preset row [Vanilla, Recommended, Enhanced; press twice to apply], settings or category rows, Restore defaults, and the selected setting's description at the bottom; lists scroll with Up/Down, PgUp/PgDn, Home/End, wheel and arrows; Back returns to the row you came from; pages say above their rows when changes apply at next start. `sa_modern` describes Options > Display Setup leading to five pages — Screen, Graphics, Interface, HUD, Other — each with its own Restore Defaults except where removed, and INI writes that fall back and report bad values atomically. DE itself uses Controls, Game, Graphics, Sound, Options tabs; its graphics page is a long graded options list.)
Sources: [WidescreenFixesPack GTA SA Fusion Fix docs](https://github.com/ThirteenAG/WidescreenFixesPack/blob/master/.github/docs/gtasa.md), [sa_modern settings reference](https://raw.githubusercontent.com/Almamu/sa_modern/main/docs/settings.md), [DE-style settings menu mod listing](https://libertycity.net/files/gta-san-andreas/234420-the-definitive-ui-gta-san-andreas.html), [PCGamingWiki — GTA SA](https://www.pcgamingwiki.com/wiki/Grand_Theft_Auto:_San_Andreas).
- Strengths: this is the proof that native SA pages can do presets, reset, descriptions, restart notices and full keyboard/mouse navigation; Restore Defaults is already a learned SA interaction; Back returns to the originating row.
- Weaknesses: 12-slot cap forces pagination; classic SA pages have minimal explanations; no native search.
- Adopt: copy the Fusion Fix plugin-page grammar into `Options > Advanced > SkyGFX+`; native look is non-negotiable.

### 2.4 CD Projekt Red

**Witcher 1 EE / Witcher 2** (Options panel with Game, Video, Sound, Controls and an Advanced area; Witcher 2 exposes extra settings such as texture downscale and texture memory budget).
Sources: [Witcher Wiki — Options](https://witcher-games.fandom.com/wiki/Options), [GOG forum — Witcher 2 advanced settings](https://gog.com/forum/the_witcher_2/the_witcher_2_advanced_settings_revealed/page1).
- Strengths: clean top-level categories; an Advanced place for technical settings.
- Weaknesses: little explanation; raw technical values; no presets or reset for advanced values.
- Adopt: name categories in player language; Advanced must still be described.

**Witcher 3** (two graphics menus — Graphics and Post Processing; four presets on each; levels Low..Ultra; every setting applied in real time, no restart required; HUD Configuration later renamed Interface).
Sources: [PCGamingWiki PC Report — Witcher 3](https://community.pcgamingwiki.com/topic/1215-pc-report-the-witcher-3-wild-hunt), [PCGamingWiki — Witcher 3](https://www.pcgamingwiki.com/wiki/The_Witcher_3:_Wild_Hunt).
- Strengths: real-time apply is the default; presets on both pages; clear grading levels.
- Weaknesses: splitting Graphics/Post Processing doubles navigation; no FOV; weak option descriptions.
- Adopt: live apply as the default behavior; presets scoped per feature group; avoid splitting one topic into sibling menus.

**Cyberpunk 2077** (Graphics has Quick Preset; changing any row below switches it to Custom; a built-in benchmark is launched from Settings; restart requests are surfaced; Accessibility became its own tab in 2.1 with colourblind modes, subtitles, text size, aim assist, motion-sickness options, larger HUD elements, larger fonts affecting most tooltips/settings screens).
Sources: [CDPR support — Accessibility features](https://support.cdprojektred.com/en/cyberpunk/pc/gameplay/issue/1661/accessibility-features-1), [sekin.in graphics guide](https://sekin.in/cyberpunk-2077-graphics-settings-explained-ray-tracing-dlss-fsr-pc-guide), [PumpTweaks](https://pumptweaks.com/games/cyberpunk-2077), [gamingpcbuilder](https://www.gamingpcbuilder.com/cyberpunk-2077-best-settings-fps-boost/).
- Strengths: explicit preset-vs-Custom state; benchmark sits next to graphics; accessibility consolidated and font scaling reaches settings screens.
- Weaknesses: option volume; restart requests appear late; benchmark is external to the page (source claims vary).
- Adopt: "preset -> Custom on edit" rule; surface restart requirement at edit time; make menu text scaleable/readable; group motion-reduction toggles.

### 2.5 SA mod-loader menus and INI-centric mods

**SleekConfig** (shared SA in-game settings for mods; categories, page tabs, sections, search, mod icons; toggles/sliders/dropdowns/colors/text/key; presets per mod with save/replace/load and a dropdown at the top of each mod page; fine Slider Shift-drag 10x, arrows/wheel step; Save Mod, Save All, Restore Saved, Defaults; one row per option with aligned controls; restart/reload flags are labels and the mod controls apply timing; bad preset rows are skipped; hotkey depends on the loader).
Sources: [SleekConfig README](https://github.com/pedrolecio/SleekConfig), [SleekConfig SETTINGS.md](https://github.com/pedrolecio/SleekConfig/blob/main/docs/SETTINGS.md).
- Strengths: the closest SA-native framework for this work; search, per-mod presets, fine slider control, reset/save separation.
- Weaknesses: overlay/ImGui look, not the game's own menu; restart flags are informational only; mod integration surface.
- Adopt: fine-step + step metadata; section headers; Save vs Defaults separation; skip invalid preset rows.

**CLEO / MoonLoader / SA-MP menus** (CLEO menu controls scripts, cheats and options; MoonLoader is a modern Lua replacement for CLEO; community menus are typically hotkey-opened lists of commands or scripts).
Sources: [CLEO-iOS README](https://github.com/squ1dd13/CLEO-iOS/blob/main/README.md), [LibertyCity Lua scripts](https://libertycity.net/files/gta-san-andreas/mods/lua-scripts/sort-hitsD/page-1/).
- Strengths: low ceremony, hotkey access, familiar to SA players.
- Weaknesses: flat list, no defaults/presets/help, settings live only in scripts, poor discoverability.
- Adopt: keep hotkey access to the full editor; do not model player settings on a cheat list.

**INI-centric mods (original SkyGFX, SilentPatch, MixSets, Open Limit Adjuster)** — behaviour is configured in INI files; comments are the documentation; installers ship defaults.
Sources: [aap/skygfx](https://github.com/aap/skygfx), [SilentPatch](https://github.com/CookiePLMonster/SilentPatch), [Open Limit Adjuster thread](https://gtaforums.com/topic/736512-open-limit-adjuster/), [Modding GTA SA essentials (MixSets in INI)](https://youtube.com/watch?v=AYmrSyqyppc&vl=en) (secondary).
- Strengths: diffable, shareable, recoverable without UI; stable authority.
- Weaknesses: discoverability; typos are silent; no feedback; restart semantics unclear.
- Adopt: one settings store — native rows write the same INI keys via the same `saveConfigTo` path; comment-preserving writes; invalid values reported and defaulted (as `sa_modern` does).

**SkyGfxDE (Definitive Edition)** (Dear ImGui overlay opened with Ctrl+Shift+M; header has Effect on + toggle key, Save, Reload, and a warning when a conflicting in-game option is on; tabs Colour, Sky & fog, Lighting, Effects, World, Info; settings tabs hold controls only and all live readouts are in Info; every slider has a typed-value box for values beyond range; one-click recommendation button; A/B look toggle; Ctrl+Shift chord defaults for 60% keyboards; Save writes INI).
Source: [RAZORRZR0/SkyGfxDE](https://github.com/RAZORRZR0/SkyGfxDE).
- Strengths: exact same problem domain as SkyGFX+; clean split of controls vs readouts; conflict banner; one-click fix; save/reload header; A/B compare; keyboard-layout-aware hotkeys.
- Weaknesses: overlay rather than native; still ImGui-styled; World debug tools and look controls share one window.
- Adopt: header Save/Reload + conflict warning; Info/Diagnostics separation; A/B toggle as a Global look on/off key; typed-value entry fallback via overlay.

## 3. General UX guidance

- **Progressive disclosure** is the core pattern: show the options needed for the current task, defer advanced or rarely used controls to a secondary surface ([NN/g](https://www.nngroup.com/articles/progressive-disclosure/), [IxDF](https://ixdf.org/literature/topics/progressive-disclosure)). In games this means recommended defaults + basic controls first, advanced later ([IndieKlem — intuitive in-game menu](https://indieklem.substack.com/p/9-creating-an-intuitive-in-game-menu), [positioniseverything](https://positioniseverything.net/best-video-game-menus)).
- **Presets + advanced**: users start from a named preset and edit only what matters; the preset must display Custom once edited (Cyberpunk Quick Preset; Community Shaders simple-mode presets).
- **Change-apply-revert**: live apply where safe, deferred/batched apply where expensive (RTX Remix), explicit Save/Reload (ReShade, SkyGfxDE), and deliberate preset apply (Fusion Fix press-twice). Never hide whether a change is live or pending.
- **Reset per row and per section**, plus Reset All with confirmation (RTX Remix, sa_modern, Fusion Fix; SkyUI `OnOptionDefault`).
- **Search/filter** for large option sets (ReShade, Community Shaders, SleekConfig). When the native surface cannot search, make the Quick page the curated entry and keep the full editor searchable in the overlay.
- **Tooltips/descriptions**: selected-row description (Fusion Fix, SkyUI highlight) beats hover-only; disabled rows must still explain why (Community Shaders); mark changed values "(overridden)" (RTX Remix).
- **Live preview + A/B**: live updates; a temporary look on/off toggle for comparison (SkyGfxDE); benchmark hint where a real benchmark exists (Cyberpunk).
- **Controller/keyboard navigation**: Up/Down, PgUp/PgDn, Home/End, wheel, arrows, Back returns to the originating row (Fusion Fix); controller exit from overlay (Community Shaders PR #1502); vanilla helper-text prompts.
- **Accessibility**: larger fonts across settings screens/tooltips (Cyberpunk 2.1), no colour-only state, reduce-motion toggles grouped, no timed confirmations, readable contrast.
- **Confirmation for destructive or restart-gated actions**: reset, overwrite preset, apply a preset that changes restart-only values; show restart-required text inline at edit time.

## 4. Ranked design principles for the SkyGFX+ native menu (24)

1. **The native menu is home; the overlay is the full editor.** Every native row writes the same INI keys through the same registry/`FinishRowEdit` path; the overlay stays the searchable, full-inventory fallback. (repo axiom; `native-feature-parity`; SkyGfxDE)
2. **Quick page first.** Twenty key settings, then categories, then per-effect pages, then Advanced. (page-map P:ROOT/P:QUICK; progressive disclosure)
3. **Preset row leads Quick/root; edit any row -> Custom.** Show Custom explicitly. (Cyberpunk Quick Preset; `presets.cpp` + `gamePreset=CUSTOM`)
4. **Preset apply is deliberate.** Press-twice/confirm for preset rows; never silently overwrite explicit values. (Fusion Fix; MCM default confirm)
5. **Every row has a default and a reset path.** Registry defaults (`kKeyDefaults`, `RowDefaultValue`) must be reachable natively, not overlay-only. (SkyUI `OnOptionDefault`; SleekConfig Defaults)
6. **Restart-required rows say so at the row and at page level.** Use `RowNeedsRestart` list; batch page notice "applies at next start". (Fusion Fix; Cyberpunk; RTX Remix)
7. **Expensive changes are deferred, not dragging live.** Batch/commit on page leave or Back for rebuild-class settings, with a visible pending cue. (RTX Remix)
8. **Show effective state, not just stored state.** Overridden, inactive, greyed and read-only rows need a short reason (`RowHardOverride`, `RowInactiveReason`, `RowIsGrey`). (RTX Remix "blocked"; Community Shaders disabled tooltip)
9. **Selected row's description at the bottom.** One line of plain language, including units and default. (Fusion Fix; SkyUI highlight)
10. **Changed values are marked.** "(modified)" / "(overridden)" in the row or value column; unchanged default rows stay quiet. (RTX Remix)
11. **Scoped reset + Reset All, both confirmed.** Per-page Restore Defaults, plus Reset All for every SkyGFX+ key. (RTX Remix; sa_modern; Fusion Fix)
12. **Diff-only or comment-preserving INI writes, atomic.** Preserve user comments/key order; write to temp then rename; report bad values. (RTX Remix diff-only; sa_modern atomic write)
13. **Save/Reload header actions + look toggle.** Root `Save INI now`; add `Reload`; keep a global A/B "Effect on" hotkey shown next to its row. (SkyGfxDE; ReShade reload)
14. **Key rebinding with conflict check and chord defaults.** Ctrl+Shift chords work on 60% keyboards; capture reports conflicting controls; never silently steal vanilla keys. (SkyGfxDE; SkyUI keymap conflict)
15. **Masters before children; disabled children explain themselves.** Master toggle on top of each effect page; parameters follow `RowIsGrey`/inactive rules. (Community Shaders; ReShade enabled-only params)
16. **Search for the full inventory lives in the overlay; native gets Quick + category index.** Do not fake a text field the native frontend cannot host without a custom input screen. (ReShade/CS search; `native-stage2b` limits)
17. **Fixed row grammar, short labels, right-aligned values.** Labels fit 320-wide row budget; values never clipped; formats ON/OFF, enum name, `%.2f`/`%d`. (RTX Remix `SettingsRowWidthTest`; page-map §3.1)
18. **Full keyboard/mouse/controller navigation with cursor memory.** Up/Down, PgUp/PgDn, Home/End, wheel, on-screen arrows; Back returns to the row that opened the page. (Fusion Fix; MCM; repo polish `parentItem`)
19. **Keep vanilla visuals and sounds.** Selection arrow, title font, helper text, vanilla highlight/select/back sounds; 12-slot cap respected. (`native-menu-polish`; GTA V/Rockstar row grammar)
20. **Info/Diagnostics is a separate page from controls.** Live readouts, coverage, logs and profiler belong in Advanced or the overlay, not mixed into tuning rows. (SkyGfxDE Info tab; ReShade Log/Statistics)
21. **Conflict banner with a one-click fix.** When `vanillaMode`, `legacyFaithful`, `gta5Mode` or pipeline/pipes disagree, say so at the top and offer one action. (SkyGfxDE warning + fix button; `native-feature-parity` conflicts)
22. **Accessibility is a first-class page/group.** Motion-reduction (motion blur, camera effects) in one place; overlay font/theme scaling; never colour-only; readable contrast. (Cyberpunk 2.1; Community Shaders themes/fonts)
23. **No silent failures.** Invalid INI values default and log; failed hooks surface in Advanced or overlay, not as an empty row. (sa_modern; RTX Remix log)
24. **A callsheet for every test.** Every native page, row and action gets a one-line receipt in the log; docs map pattern -> page -> key. (repo receipts `[NativeMenu]`; this document's §5)

## 5. Mapping: borrowed pattern -> SkyGFX+ page / feature

| Borrowed pattern | Source | SkyGFX+ page / feature (grounded in page map) |
|---|---|---|
| Persistent preset/dropdown + explicit Custom | ReShade Home; Cyberpunk; SleekConfig | `P:ROOT` "Presets & Config" and Quick S0 Preset; manual edit sets `preset=CUSTOM`; `presets.cpp` + `derivePipelineFromPipes` |
| Press-twice preset apply | Fusion Fix (Vanilla/Recommended/Enhanced) | Quick S0 Preset; `P:PRESETS`; add confirm state in native row edit before `ApplyPreset` |
| Quick settings page (20 keys) | Progressive disclosure; ReShade Home | `P:QUICK` / `P:QUICK2`; keep first on root after Presets |
| Feature search + active-first sort | Community Shaders; ReShade | Overlay only (ImGui search); native Quick is the curated discovery path |
| Master toggle before params; disabled-row tooltip | Community Shaders; ReShade | Per-effect pages: SSAO, DOF, Bloom, Motion blur, God rays, Sun shafts, Height fog, Film grain, Colour filter, GTA IV, SSS, Radiosity, Pipe chain, VCS trails |
| Enabled-only params / gated rows | ReShade; `RowGate` | `RowIsGrey`, `RowInactiveReason`, `RowHardOverride`; e.g. colour filter forced under PBR->Modern |
| Per-row default + reset | SkyUI `OnOptionDefault`; SleekConfig Defaults | Every editable row via `RowDefaultValue` / `ResetRowToDefault`; expose as native row action, not just ImGui |
| Per-page Restore Defaults | RTX Remix; sa_modern; Fusion Fix | Section pages (SSAO1, DOF1, WATER1..4, VEH1..3, SHADOW1..2...); add to foot of each page; confirm via press-twice |
| Reset All | RTX Remix landing `Reset All` | Root action "Reset all SkyGFX+ settings" with confirmation; currently only overlay `Reset section defaults` sits in `P:ADV5` |
| "(overridden)" / changed marker | RTX Remix tooltips | Row value suffix when value differs from `RowDefaultValue` or is hard-overridden |
| Restart-required badge + page notice | Fusion Fix; Cyberpunk; RTX Remix | Restart set in `menu_rows.cpp` (`disableClouds`, `fixPcCarLight`, `treeWind`, `legacyFaithful`, `shadowMode Off`, etc.); label row and show notice above rows |
| Deferred apply for expensive rows | RTX Remix "apply on leaving page" | Startup/rebuild rows (shadow mode, legacy faithful, qualityPreset load-only, fixPcCarLight, treeWind); persist on edit, apply next launch; banner tells the truth |
| Conflict warning + one-click recommendation | SkyGfxDE | Root/page banner for pipeline vs buildingPipe/vehiclePipe/colourFilter mismatches; `vanillaMode` / `legacyFaithful` / `gta5Mode`; action row clears the conflict |
| A/B look toggle keyboard shortcut | SkyGfxDE Effect on | Global Effect on/off row + chord (e.g. Ctrl+Shift+E) on General page; reuse existing effects master rather than adding a second switch |
| Save / Reload header actions | SkyGfxDE; ReShade | Root actions `Save INI now` (exists), add `Reload INI`; persist on Back as fallback; never `CMenuManager::SaveSettings()` |
| Key capture with conflict check | SkyUI MCM | General/Advanced hotkey rows (`keySwitch`, `keyReload`) — replace raw int step with capture screen or overlay precise-entry if no native capture |
| Selected-row description footer | Fusion Fix; SkyUI highlight | Per-page footer line for the highlighted row; native helper text is action-bound so needs a custom draw line above vanilla helper |
| Up/Down/PgUp/PgDn/Home/End/wheel/arrow nav; Back returns to row | Fusion Fix; repo `parentItem` | Already in `menu_native.cpp` (12-slot pagination, parent cursor); keep and document |
| Info vs Controls separation | SkyGfxDE Info tab; ReShade Log/Statistics | `P:ADV*` diagnostics/INI reference/coverage; static readouts (`RK_STATIC/RK_NONE/RK_INIINT`) grouped in Advanced or overlay, not mixed into tuning rows |
| Typed value beyond slider range | SkyGfxDE slider value box | Numeric `RK_INT/RK_FLOAT` native Accept opens overlay precise entry (existing stage2b behaviour); keep and label |
| Larger fonts / reduced motion / no colour-only | Cyberpunk 2.1; Community Shaders themes | General/PC QoL page: motion-blur/effects grouping; overlay font/theme; native contrast from fixed `kCol*` table |
| Search across all sections/rows | ReShade; Community Shaders | Overlay `DrawReferencePane` / All Settings coverage; optionally future native "Quick favourites" page |
| Probe/benchmark hint | Cyberpunk Run Benchmark | SkyGFX+ has no built-in benchmark; instead A/B look toggle + `skygfx_dbg.log` / profiler rows in Advanced; document what to test |
| Diff-only / atomic config writes | RTX Remix; sa_modern | `IniPathForSlot` + `saveConfigTo` + `MenuWriteMissingIniKeys`; preserve comments where possible, write temp+rename, log clamp/fallback |
| Per-plugin settings page | Fusion Fix Options > Plugins | `Options > Advanced > SkyGFX+` root -> category -> section; short labels, right values, native row look |

## 6. Anti-patterns to avoid

- **Raw INI-tree UI** (ENB-style): exposing config sections as menus without plain-language labels or grouping.
- **Overlay-only settings**: the native menu cannot be a curated subset; 186 parsed-but-undocumented keys must not become hidden keys.
- **Silent restart-required changes**: applying a startup-only value live or pretending it took effect.
- **Live-rebuilding expensive settings during slider drag**: rebuild on release/page leave, with a visible pending state.
- **Preset apply without confirmation**: overwriting user customisation in one click.
- **Reset without confirmation** or a single "Reset All" that also reaches nested tables (RTX Remix documents its own trap).
- **Duplicate rows with divergent state** (40 duplicate keys / 85 rows found in `native-feature-parity`): dedupe, or make mirrors read the same store and show the same value.
- **Hidden disabled rows**: a greyed row must still be reachable and explain why.
- **Colour-only state** (selected/disabled/overridden): pair colour with text markers and the selection arrow.
- **Truncated labels/values** or mixed formats (`Name (v)`, bare `1/0`): fixed row grammar, ON/OFF, enum name, fixed decimals.
- **Unverified tooltips/descriptions**: RDR2's HDR tooltip is documented as wrong; every SkyGFX+ description must match `kKeyDefaults` and code.
- **Fake native text input/search**: if the native frontend cannot host it cleanly, point to the overlay and keep Quick curated.
- **A second settings store**: any native row writing anywhere except the existing INI path breaks the repo's A7 promise.
- **Unbounded custom confirm timers or stacked modals**: native SA menus have no modal stack; use press-twice strings and Back semantics.
- **Key collisions and unreachable hotkeys**: chord defaults, conflict reporting, and no capture while a modal/overlay is open.
- **Dumping developer diagnostics into the player flow**: profiler, coverage and INI-key lists stay in Advanced/overlay.

## 7. Sources

Primary/repo-grounded:
- `docs/reports/native-menu-page-map.md`, `docs/reports/native-menu-polish.md`, `docs/reports/native-menu-feature-parity.md`, `docs/reports/native-settings-menu-plan.md`, `docs/plans/effects-menu-overhaul.md` (§6).
- Community Shaders: [Nexus](https://nexusmods.com/skyrimspecialedition/mods/86492) · [FAQ wiki](https://github.com/community-shaders/skyrim-community-shaders/wiki/FAQ/14a948b576a6f62ed6618ab25bcf7c231d4b48e4) · [FeatureListRenderer.cpp](https://github.com/community-shaders/skyrim-community-shaders/blob/f12a995e286d62c09516b83db044d50dcd97b415/src/Menu/FeatureListRenderer.cpp) · [simple mode](https://github.com/community-shaders/skyrim-community-shaders/commit/374f132f91052aa09659c3bb93e421244fbf463f) · [PR #1599](https://github.com/community-shaders/skyrim-community-shaders/pull/1599) · [PR #1178](https://github.com/community-shaders/skyrim-community-shaders/pull/1178/files/f3e0e6169f1099210d464e7542dc678ddef8f7ea) · [PR #1503](https://github.com/community-shaders/skyrim-community-shaders/pull/1503).
- SkyUI MCM: [Option Types](https://github.com/schlangster/skyui/wiki/MCM-Option-Types) · [SkyUI docs](https://nexusmods.com/skyrimspecialedition/mods/12604?tab=docs) · [MCM Helper layout](https://github.com/Exit-9B/MCM-Helper/wiki/Menu-Layout).
- ReShade: [Marty's Home tab](https://guides.martysmods.com/reshade/gui/home) · [ReShade Guide GUI](https://github.com/martymcmodding/ReShade-Guide/wiki/GUI) · [XModBox](https://xmodbox.com/en/guide/advanced/reshade-overlay) · [runtime_gui.cpp](https://raw.githubusercontent.com/crosire/reshade/main/source/runtime_gui.cpp).
- ENB: [input docs](http://enbdev.com/doc_input_en.htm) · [STEP guide](https://wiki.step-project.com/Guide:ENBseries_INI/Global) · [editor note](http://enbdev.com/doc_skyrim_presetconvertion_en.htm).
- Special K: [Tools](https://wiki.special-k.info/specialk/tools) · [files](https://wiki.special-k.info/specialk/files) · [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Special_K).
- RTX Remix: [Minecraft SETTINGS.md](https://github.com/NVIDIAGameWorks/rtx-remix-minecraft/blob/main/docs/SETTINGS.md) · [runtime user guide](https://github.com/NVIDIAGameWorks/rtx-remix/wiki/Runtime-User-Guide/e1fcb1dd34d7caa4df2f233d5002b5c7cf32359a).
- Rockstar: [Can I Play That GTA V](https://caniplaythat.com/2022/03/16/gta-v-accessibility-menu-deep-dive-ps5/) · [0resmon pause menu](https://docs.0resmon.org/0resmon/0r-resources/0r-pausemenu/gameplay) · [PCGamingWiki RDR2](https://www.pcgamingwiki.com/wiki/Red_Dead_Redemption_2) · [Fusion Fix SA docs](https://github.com/ThirteenAG/WidescreenFixesPack/blob/master/.github/docs/gtasa.md) · [sa_modern settings](https://raw.githubusercontent.com/Almamu/sa_modern/main/docs/settings.md) · [PCGamingWiki GTA SA](https://www.pcgamingwiki.com/wiki/Grand_Theft_Auto:_San_Andreas).
- CDPR: [Witcher wiki Options](https://witcher-games.fandom.com/wiki/Options) · [Witcher 2 advanced settings](https://gog.com/forum/the_witcher_2/the_witcher_2_advanced_settings_revealed/page1) · [PC Report Witcher 3](https://community.pcgamingwiki.com/topic/1215-pc-report-the-witcher-3-wild-hunt) · [CDPR Cyberpunk accessibility](https://support.cdprojektred.com/en/cyberpunk/pc/gameplay/issue/1661/accessibility-features-1) · [sekin.in](https://sekin.in/cyberpunk-2077-graphics-settings-explained-ray-tracing-dlss-fsr-pc-guide) · [PumpTweaks](https://pumptweaks.com/games/cyberpunk-2077).
- SA mods: [SleekConfig](https://github.com/pedrolecio/SleekConfig) · [SETTINGS.md](https://github.com/pedrolecio/SleekConfig/blob/main/docs/SETTINGS.md) · [SkyGfxDE](https://github.com/RAZORRZR0/SkyGfxDE) · [CLEO-iOS](https://github.com/squ1dd13/CLEO-iOS/blob/main/README.md) · [aap/skygfx](https://github.com/aap/skygfx) · [SilentPatch](https://github.com/CookiePLMonster/SilentPatch) · [OLA thread](https://gtaforums.com/topic/736512-open-limit-adjuster/).
- UX: [NN/g Progressive Disclosure](https://www.nngroup.com/articles/progressive-disclosure/) · [IxDF](https://ixdf.org/literature/topics/progressive-disclosure) · [IndieKlem in-game menu](https://indieklem.substack.com/p/9-creating-an-intuitive-in-game-menu) · [positioniseverything](https://positioniseverything.net/best-video-game-menus).

Dead/unusable during research (not cited): `support.rockstargames.com/articles/1FKIriVNBHL72WZ0hrVT8u` (timeout), `gamebrew.org/...Graphics_and_Options_Mod` (404), `docs.omniverse.nvidia.com/.../remix-runtimeinterface-overview.html` (redirect to llms.txt), `modding.wiki/en/skyrim/developers/community-shaders` (empty), Polygon RDR2 guide (redirect block).

Fix type: docs | Duration: 2026-12-25T16:07:59Z-2026-12-25T16:08:46Z | Files: docs/reports/menu-benchmark-research.md
