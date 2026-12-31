# Deep-Audit Master Plan (DA10 consolidation)

Status: SKELETON - no DA1-DA9 reports existed when this lane ran.
Consolidation run: 2026-12-20T20:14-20:16 UTC.
Project: C:\Dev\shaisse_hub\skygfx_plus.

## 0. Sources checked

`docs/reports/` contained only `screenshots/` (3 unrelated screenshot notes:
`gta_sa_1VEU6nIZkK.md`, `gta_sa_LtT1fVC7rx.md`, `gta_sa_umyBmeYzTv.md`).
No `deep-audit-*.md` file existed anywhere under the project tree
(checked `docs/**/deep-audit*`, `find -iname "*audit*"`, and the sibling
directories of the hub checkout) at 2026-12-20 20:14-20:15 UTC.

The lane topics for DA1-DA9 are defined by the parent session and were not
transmitted to DA10; sections below are keyed by lane id only.

## 1. Per-lane reports

### DA1
pending DA1

### DA2
pending DA2

### DA3
pending DA3

### DA4
pending DA4

### DA5
pending DA5

### DA6
pending DA6

### DA7
pending DA7

### DA8
pending DA8

### DA9
pending DA9

## 2. Merged issue table (issue -> severity -> best fix)

| # | Issue | Severity | Best fix | Cross-system deps | Systems that must change together | Expected efficiency gain |
|---|-------|----------|----------|-------------------|-----------------------------------|--------------------------|
| - | none merged yet (0 issues) | - | - | - | - | - |

Merged issue count: 0.

## 3. Conflicts between lanes

None detectable - no lane has reported a claim, owner or fix yet.

Resolution rule to apply once reports land: prefer the claim backed by
file:line evidence reproducible in this tree over a claim backed by inference;
mark unresolved when both sides have reproducible evidence.

Unresolved conflicts: none.

## 4. Ordered repair sequence

pending DA1-DA9 (no issues to order yet).

Template that will be applied per step when reports land:
1. Order by touched-file size ascending; run the sequence up the chain.
2. Per step, "simplify as you go": if the fix adds a branch/toggle for a
   legacy path that no shipped config uses, fold or delete it in the same step.
3. Per step, toggle/legacy check: confirm the INI key exists, has a sane
   default, is read by `readIni` (src/core/main.cpp), and that turning it off
   reproduces the pre-fix behaviour.

## 5. ImGui organization

Tab/section layout shell (existing, from `src/core/debugmenu_ui.cpp:3821-3905`,
`s_menuSections`; two categories `MC_GENERAL` and `MC_GRAPHICS`):

- GENERAL
  - Overview (DrawMainPane) - pipeline, masters, presets
  - **PC Quality-of-Life** - NEW group, requested by this plan
    - Every toggle: pending DA1-DA9 (membership merged from lane reports;
      no toggle is recorded as a QoL member yet)
  - Advanced (DrawAdvancedPane) - shields, textures, diagnostics,
    profiler, hotkeys, startup keys, inventories
- GRAPHICS
  - SMAA, SSAO, Depth of field, Bloom, Motion blur, God rays, Sun shafts,
    Height fog, Tonemap, Film grain, Colour filter, IV grade,
    Screen-space SSS, Radiosity, Pipe chain / SSR, VCS trails, Water,
    Clouds, Buildings, Vehicle, Vegetation, Lighting, Lighting & Sky, Peds

Lane-driven additions to each section: pending DA1-DA9.

## 6. Blocked on user decisions

- Whether to re-run DA10 once DA1-DA9 reports exist (currently the only
  blocker: nothing to merge).
- Conflict ownership when two lanes claim the same fix (none yet).
- Default on/off for every new PC Quality-of-Life toggle (none proposed yet).
- Which legacy behaviour, if any, stays behind a compatibility toggle per
  repair step (none proposed yet).
