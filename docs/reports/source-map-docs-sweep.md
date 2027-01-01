# Source-map documentation sweep — execution report

Date: 2026-12-31 · Lane: documentation sweep · Executed the 9 fixes from
`docs/reports/source-coverage-map.md` §8, prioritized by §7 rankings (R1 → R2 → R3).
Scope enforced: **DOC-ONLY** — writes limited to `docs/**` + `AGENTS.md` + tool output
(`docs/ini_map.md` via `tools/ini_map.py --md`). No `src/`, no shaders, no INI/config writes to
`E:\games`, no build, no taskkill.

## Checklist

| # | Item (§8) | Status | Result |
|---|---|---|---|
| 1 | `docs/reports/hook-inventory.md` — all hook addresses w/ file:line, purpose, doc flag; render-critical clusters get fuller treatment | ✓ | 241 lines. Literal scan: **149 call lines → 135 unique install addresses** (`InjectHook`/`InterceptCall`/`Nop`/`Patch`, comments + `MemoryMgr.h` excluded) + **56 table/constant-driven sites** (§H) + **23 other-mechanism sites** (§I: radar trampolines, `injector::MakeCALL` ×19, WndProc, clump sites, skin pointer-slot) ≈ **214 unique addresses**. Full treatment of the PostFX-frame cluster (0x53EAD3 / 0x53E227 / 0x53EABF / 0x7FB824-8A6) and shadow cluster (`kStencilPassAddr` 0x7113B0, `kCompositeCallAddr` 0x71167F, 0x53DDD6/0x53E0BE, 13 decal sites, site table). §A carries the 22 pre-documented rows with citations; every other row flagged GAP→this file; §J = SilentPatch conflict notes. **Count delta vs the map's headline (107 unique / 138 calls) is documented in §0** — the map used a looser grep that missed table-driven sites; this file supersedes it as enumeration of record. |
| 2 | `docs/reports/receipt-catalog.md` — all receipt tags grouped, known meanings + inferred + UNKNOWN | ✓ | 511 lines, **400 tags** in 15 subsystem groups (Race / Config / Core / Ped / Extras / RW / 10 render groups) + §Other for non-`dbglog` helpers. **63 K · 302 I · 35 UNKNOWN** with a K/I/? legend (K = cited existing doc; I = explicitly labelled inference; ? = `UNKNOWN (call site: file:line)` — nothing fabricated). `[Race]` ×87 matches the map's figure. Seeds: `receipt-health.md`, `angel-receipt-coverage-verify.md`, source-coverage-map §3. |
| 3 | INI docs regen — `python tools/ini_map.py --md` (supported) + dead-key marks + `[Race]`/`[World]`/`[General]` stubs | ✓ | `tools/ini_map.py --md` **is supported** → generated `docs/ini_map.md` (435 lines: 363 keys → consumers/code default/verdict; 280 OK, 1 DEAD `ragdollEnable`, 82 NO-DEFAULT). `INI Configuration.md` edits: machine-map pointer in Overview; new `## [Race] / [World] / [General] sections` (12+4+1 keys with parse lines); new `## INI-only keys (no menu row)` (14 keys, 4 user-facing flagged); DEAD-key note (`ragdollEnable`); See-Also links. **The 13 documented-but-dead keys were already marked** (`NOT PARSED`/`RETIRED`/`Deprecated`, "Verified 2026-12-26") — re-verified, no edit needed. The 186-key gap is closed mechanically by `docs/ini_map.md` + pointed to from the doc. |
| 4 | Stale `docs/File Inventory.md` | ✓ | Banner + count line only (per brief preference): "STALE — superseded by source-coverage-map.md", correct counts inline (281 src / 98 HLSL / 107 hooks / ~400 tags / 325 INI keys); body left as historical snapshot. |
| 5 | `AGENTS.md` expansion — subsystem map, <~40 lines, existing sections intact | ✓ | 25 lines appended as `## Subsystem map` (table: core/render/race/world/entities/extras/rw with purpose + key files + pointers to source-coverage-map / hook-inventory / receipt-catalog / ini_map / INDEX) + 4 subsystem gotchas (dead IDRs, modeManager stub, FindResource idiom, File Inventory stale). Build/Rules/Gotchas/Hooks sections untouched (`git diff AGENTS.md` = +25 lines only). |
| 6 | `docs/INDEX.md` router | ✓ | Created (absent before): one page linking coverage/inventories, audits & interaction (asi-interaction-audit, aces20-official-alignment, dead-shader-resources, menu-row-gaps), fixA/fixB + DoD grading reports, crash/forensics, deep-audit/MASTER-TODO indexes, selected reference docs — 1-line descriptions each. `docs/00 - Index.md` (Obsidian MoC) left as-is and referenced. |
| 7 | `docs/reports/menu-row-gaps.md` — 14 no-row keys + 9 orphan rows, report only | ✓ | 63 lines, both tables + re-verification column. **Found and documented 3 corrections to the map:** `normalMapPlayerOnly` *has* native-menu rows (`menu_core.cpp:250,253`); `ambientClampEnable` and `transparencyEnable` are parsed under `[Ped]` (`main_config.cpp:2520/2550`) — not orphans; orphan list shrinks to 5 true row-only keys (`ivGradePreset`, `radiosityType`, `vanillaMode`, `waterPreset`, `reflectionStyle`), 2 external readers, 2 `[Ped]` keys. `grassInstancing` row removal + stale defaults entry noted. No menu code touched. |
| 8 | `docs/reports/dead-shader-resources.md` — 4 dead IDR + 13 unembedded CSOs, report only | ✓ | 64 lines. All claims **re-verified by grep**: 4 `IDR_*` = 0 `src/` refs; 13 `.cso` exist on disk with 0 `Resource.rc` refs; `IDR_SKINPBR` = 1 ref (commented loader line `pipeline_shaders.cpp:509`); 2 dead root HLSL; plus the `FindResource` vs `ownPS/ownVS` idiom inconsistency. Follow-ups assigned to owning lanes (not executed). |
| 9 | 6 distillable design docs — list only, do not write | ✓ | Listed in this report below. |

## Item 9 — the 6 distillable design docs (NOT written, per brief)

1. **Forward+ rendering** — cluster light pipeline design; distil from `forwardplus*`/`fp_*` leak
   audits + 6 existing mentions (source-coverage §7.11). ~60 lines.
2. **Motion FX + sprite shields** — `motion_fx.cpp`, corona/sprite/flush shields unified view;
   distil from `corona-master.md`, `sprite-windows-unified.md`, leak audits.
3. **ZState / state contract** — `zstate.cpp` + `state_txn`/`state_sync` doctrine as a root doc;
   distil from `state-sync-extended-audit.md`.
4. **Interior shadows** — `interior_shadows.cpp` root design doc; distil from `interior-shadows.md`
   report.
5. **Texdb** — texture-database design (4 TUs + lookup/detail/parse); distil from
   `deep-audit-extras-rw.md` (root doc currently = 1 mention).
6. **gta5_mode / modeManager stub status** — stub inventory + BACKPORT-TODO contract; distil from
   header comments + source-coverage §7.6.

## Validation

- **All written files exist and are non-empty** (checked with `[ -s ]`): `hook-inventory.md`
  241 L · `receipt-catalog.md` 511 L · `menu-row-gaps.md` 63 L · `dead-shader-resources.md` 64 L ·
  `INDEX.md` 64 L · `ini_map.md` 435 L · `INI Configuration.md` 402 L (was 332) ·
  `File Inventory.md` 295 L · `AGENTS.md` 242 L (was 217) · `source-map-docs-sweep.md` (this file).
- **No src/ or shader file modified by this lane.** Baseline `git status` at lane start already
  had `M docs/reports/aces20-official-alignment.md`, `M src/core/menu_settings.cpp`,
  `M src/render/postfx_colourfilter_modern.cpp` + untracked `asi-interaction-audit.md`,
  `source-coverage-map.md` (other lanes). During the lane, concurrent lanes additionally modified
  `src/render/vehiclePipe.cpp` (line numbers drifted mid-scan — hook-inventory §0 warns re-grep
  before relying on line numbers) and `src/render/vehicle_glass.cpp`, and added
  `docs/reports/vehicle-cabin-dark.md`. **My writes are exactly:** `docs/**` (9 files incl. this
  report) + `AGENTS.md` (+25 lines) + `docs/ini_map.md` (tool output).
- **Skips:** no build, no shader compile, no game-dir writes, no menu/src edits, no deletion of
  stale docs (banner approach chosen for File Inventory per brief).

## Issues surfaced

- `source-coverage-map.md` headline counts differ from re-scans: hooks **107/138 → ~214 unique
  enumerated** (table-driven sites were outside its grep), receipts **379 → 400** (race `*_Log`
  wrappers + `Shadows_Receiptf` family), menu gaps had **3 factual errors** (see item 7). All
  deltas documented in the respective reports rather than silently "fixed".

Footer: `Fix type: documentation sweep (source-coverage §8) | Duration: ~50 min | Files: 10`
(`docs/reports/hook-inventory.md`, `docs/reports/receipt-catalog.md`, `docs/reports/menu-row-gaps.md`,
`docs/reports/dead-shader-resources.md`, `docs/reports/source-map-docs-sweep.md`, `docs/INDEX.md`,
`docs/ini_map.md`, `docs/INI Configuration.md`, `docs/File Inventory.md`, `AGENTS.md`)
