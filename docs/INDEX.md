# docs/INDEX.md — report router

One-page index of the major documents in `docs/` (created 2026-12-31, source-coverage §8.5).
`docs/00 - Index.md` remains the Obsidian map-of-content; this file is the flat router for
reports. Repo root pointers: `AGENTS.md` (build/rules/subsystems), `docs/Build System.md`.

## Coverage & inventories (start here)

| Doc | What it is |
|---|---|
| [`reports/source-coverage-map.md`](reports/source-coverage-map.md) | The master audit: every src/shader/tool file × documentation gap, ranked §7 gaps, §8 fix list |
| [`reports/hook-inventory.md`](reports/hook-inventory.md) | Every hook/patch install site: address → file:line → purpose → documented flag (§8.1) |
| [`reports/receipt-catalog.md`](reports/receipt-catalog.md) | All ~400 `[Tag]` log receipts grouped by subsystem with known/inferred/unknown meaning (§8.2) |
| [`reports/spec-docs-correlation.md`](reports/spec-docs-correlation.md) | Code ↔ docs correlation (render/shader + core/race): stray features, dead docs, contradictions, register-map P0s, LA-1992 spec gaps + verified G-R1–G-R6 closures |
| [`ini_map.md`](ini_map.md) | Machine-generated INI key → consumer → default map (all 363 keys; regen: `python tools/ini_map.py --md docs/ini_map.md`) |
| [`reports/ini-key-audit.md`](reports/ini-key-audit.md) | Key-level INI gap register: §A documented/dead keys, §B the 186 undocumented |
| [`INI Configuration.md`](INI%20Configuration.md) | The user-facing INI reference (hand-written tables + Race/World/General + INI-only keys) |

## Audits & interaction

| Doc | What it is |
|---|---|
| [`reports/asi-interaction-audit.md`](reports/asi-interaction-audit.md) | How skygfx interacts/conflicts with other ASIs (SilentPatch et al.) |
| [`reports/aces20-official-alignment.md`](reports/aces20-official-alignment.md) | ACES 2.0 tonemap vs official reference alignment |
| [`reports/dead-shader-resources.md`](reports/dead-shader-resources.md) | 4 dead `IDR_*` + 13 unembedded CSOs + `IDR_SKINPBR` |
| [`reports/menu-row-gaps.md`](reports/menu-row-gaps.md) | 14 parsed keys with no menu row + 9 orphan menu rows |
| [`reports/dead-source-inventory.md`](reports/dead-source-inventory.md) | Dead/never-built source inventory |
| [`reports/dedupe-architecture-audit.md`](reports/dedupe-architecture-audit.md) | Dedupe/architecture overlap audit |

## Fix / verification reports (recent lanes)

| Doc | What it is |
|---|---|
| [`reports/fixA-vehicle-pipeline.md`](reports/fixA-vehicle-pipeline.md) | Fix A: vehicle pipeline work |
| [`reports/fixB-yellow-dayclip.md`](reports/fixB-yellow-dayclip.md) | Fix B: yellow day-clip colour issue |
| [`reports/grading-tonemap-finish.md`](reports/grading-tonemap-finish.md) | DoD grading: tonemap finish line |
| [`reports/grading-contrast-fix.md`](reports/grading-contrast-fix.md) | DoD grading: contrast fix |
| [`reports/fog-vanilla-match.md`](reports/fog-vanilla-match.md) | Distance fog: vanilla-linear/Koschmieder hybrid curve match |
| [`reports/shadow-system-mcla-rage.md`](reports/shadow-system-mcla-rage.md) | Shadow overhaul: Map mode (M5) implemented + shadow style resolver + vehicle caster |
| [`reports/shadow-shading-parity.md`](reports/shadow-shading-parity.md) | Shadow shading parity pass |
| [`reports/corona-shield-refactor.md`](reports/corona-shield-refactor.md) | Corona/shield deep analysis + refactor/tidy |
| [`reports/ini-slimming.md`](reports/ini-slimming.md) | INI fix-key purge / slimming (QOL+FEATURE kept) |
| [`reports/menu-parity-gtav.md`](reports/menu-parity-gtav.md) | Menu parity sweep + GTA V-style settings overlay |
| [`reports/vehicle-presets-mcla.md`](reports/vehicle-presets-mcla.md) | Vehicle presets (MCLA/GTAIV/GTAV) + style resolver |
| [`reports/saturation-parity.md`](reports/saturation-parity.md) | Saturation/hue parity analysis |
| [`reports/yellow-foliage-drab.md`](reports/yellow-foliage-drab.md) | Yellow/drab foliage root fix (hue-preserving PostGrade) |
| [`reports/vanilla-feature-gaps.md`](reports/vanilla-feature-gaps.md) | Vanilla feature-gap survey (restorable gaps; status-annotated) |
| [`reports/smog-restore.md`](reports/smog-restore.md) | Smog restore lane |

## Crash & forensics

| Doc | What it is |
|---|---|
| [`reports/crash-master-timeline.md`](reports/crash-master-timeline.md) | Master crash timeline |
| [`reports/crash-042008-forensics.md`](reports/crash-042008-forensics.md) | Dump forensics for the 042008 crash |
| [`reports/crash-dump-signatures.md`](reports/crash-dump-signatures.md) | Dump signature catalogue |
| [`reports/crash-window-logs.md`](reports/crash-window-logs.md) / [`crash-location-history.md`](reports/crash-location-history.md) | Windowed-log analysis / crash location history |
| [`reports/black-mass-consolidation.md`](reports/black-mass-consolidation.md) | Black-mass investigation consolidation (see also `black-mass-*`) |

## Deep audits & program indexes

| Doc | What it is |
|---|---|
| [`reports/deep-audit-master-plan.md`](reports/deep-audit-master-plan.md) | DA1–DA9 index (DA10 skeleton is stale — see source-coverage §7.13) |
| [`MASTER-TODO.md`](MASTER-TODO.md) | Single index of open work |
| [`reports/docs-dedupe-index.md`](reports/docs-dedupe-index.md) | Dedupe index of `docs/reports/` (2026-12-26; newer reports not yet indexed) |
| `race-R01..R28`, `world-W01..W13`, `veg-O*/V*` reports | Per-feature report series (headers of the owning source files cite them) |

## Reference docs (selected)

- Build & shaders: [`Build System.md`](Build%20System.md), [`Shader Architecture.md`](Shader%20Architecture.md), [`Feature Hook Pattern.md`](Feature%20Hook%20Pattern.md)
- Pipelines: [`Building Pipeline.md`](Building%20Pipeline.md), [`Vehicle Pipeline.md`](Vehicle%20Pipeline.md), [`Neo Vehicle Pipe.md`](Neo%20Vehicle%20Pipe.md), [`Water Rendering.md`](Water%20Rendering.md), [`PostFX Pipeline.md`](PostFX%20Pipeline.md)
- RW/game: [`RW SDK Reference.md`](RW%20SDK%20Reference.md), [`GTA SA Key Addresses.md`](GTA%20SA%20Key%20Addresses.md), [`SkyGFX Source Code Reference.md`](SkyGFX%20Source%20Code%20Reference.md) (hook table)
- Debug: [`DEBUG_PROTOCOL.md`](DEBUG_PROTOCOL.md), [`Debug Tools.md`](Debug%20Tools.md), [`test-plan.md`](test-plan.md)

Footer: `Fix type: documentation sweep (source-coverage §8.5) | Files: docs/INDEX.md`
