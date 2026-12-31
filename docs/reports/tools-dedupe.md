# tools/ dedupe & dead-script audit

Snapshot: 2026-12-26T00:25Z working tree `C:\Dev\shaisse_hub\skygfx_plus` (branch `expIV-work`,
HEAD `24d911a` + uncommitted parallel-lane work). Read-only on tools/: this report is the only
file written.

## 0. Bottom line

1. **57 files under `tools/` (46 `.py` + 11 non-Python); 46/46 `.py` compile clean**
   (`py_compile`, 0 fail). No byte-identical duplicate files exist (sha1 over all 57).
2. **0 scripts deleted, 0 scripts edited.** Every candidate fails at least one gate in the
   deletion rule ("zero references in docs/src/scripts **AND** clearly superseded"):
   - the only zero-reference scripts are three new, untracked, functionally unique tools
     (`gemini_api.py`, `race/mcla_mission_graph.py`, `refs/scrape_la1992_refs.py`) plus
     `_archive/dff_extract.py` (archived, still the only IMG v2 extractor) — none is superseded;
   - everything superseded (`fix_build.py`, `proto.py` overlap, `_archive/*`) is still referenced
     by docs, `b.bat`, `skytool.py`, or active tool docstrings;
   - the stale-path wrappers (`tools/build.bat`, `tools/compile_shaders.bat`) are already named
     "archive/delete candidates (each needs an owner decision)" in
     `docs/reports/deep-audit-build-docs.md` §7.
3. **Consolidation already happened once** (commit `2f962f8`, 2026-08-08: `skytool.py` +
   `assets.py`/`knowledge.py`/`memory.py`/`research.py` unified CLIs, legacy scripts moved to
   `tools/_archive/`). The remaining overlap is duplicated helper code between newer clean-room
   tools (`asset/*`, `race/*`, and the build trio), documented in §4 — not merged here because
   the bodies have diverged and the files are active, untracked parallel-lane deliverables.
4. **Hardening flags** (no edits made): a live Obsidian API key is hardcoded in
   `tools/obsidian-mcp-wrapper.bat` / `.ps1`; 9 scripts still point at the foreign tree
   `E:\dev(dave)\skygfx_plus_expIV`; 6 scripts import non-stdlib packages.

## 1. Method / reproducibility

- Inventory: `find tools -type f | sort` (46 `.py`, 1 `.cpp`, 6 `.bat/.ps1/.spec/.reg`,
  `swarm/*.md|json`, `asset/beta_provenance.md`).
- References: for each file, `grep -rIl -F "<basename>" .` excluding `.git`, `__pycache__`,
  `build`, and the file itself (counts below are matching **files**, incl. docs, agent/plan
  notes and scripts). Plus an AST import scan for bare module names (`gemini_api`,
  `mcla_mission_graph`, `scrape_la1992_refs`, …) to catch `import x` without `.py`.
- Duplicate code: AST top-level function-name intersection across all 46 scripts, then
  `ast.get_source_segment` byte comparison for same-name pairs; `sha1sum` over all tool files
  for duplicate files (none).
- Dependencies: AST import scan vs `sys.stdlib_module_names` + local module/file stems.
- Validation: `python -m py_compile` on every kept `.py` (Python 3.10.11), 46 ok / 0 fail.

## 2. Classification table (all scripts)

Status legend:
- **KEEP** — active, referenced (entry point / imported / invoked in docs).
- **KEEP-ARCHIVE** — intentionally retired under `tools/_archive/` (commit `2f962f8`);
  referenced by docs or active tool docstrings; retained as reference/fallback.
- **KEEP-UNREF** — zero references, but new + unique; not superseded → kept and flagged.
- **KEEP-STALE** — referenced but stale/broken paths; owner decision required (see §5).
- **FLAG-FOREIGN** — unrelated to SkyGFX; kept pending owner decision.

### 2.1 `tools/` root (15 .py + 8 non-Python)

| script | refs | status | reason / evidence |
|---|---|---|---|
| `fast_build.py` | 278 | KEEP | Primary build driver; referenced by AGENTS.md, b.bat, workflows, skills, reports. Not touched (pre-existing working-tree edit belongs to another lane: `git status` shows `M tools/fast_build.py`). |
| `fix_build.py` | 23 | KEEP (MERGE candidate) | Legacy build driver; still invoked by `b.bat:17` and cited in `docs/Build System.md`, `docs/00 - Index.md`. `PROJECT_DIR` hardcodes `E:\dev(dave)\skygfx_plus_expIV:39`. Duplicates fast_build `build()`/`deploy()`/`compile_single_shader()`; owner decision per DA8 §7. |
| `proto.py` | 8 | KEEP (MERGE candidate) | Invoked via `b.bat` and `skytool.py:86`; hardcodes foreign `PROJECT_DIR:23` and old log name `skygfx_new_dbg.log:173`. Overlaps fast_build compile/deploy. |
| `skytool.py` | 3 | KEEP | Documented unified CLI entry point (AGENTS.md:148-164); never delete. Stale: `run_memory_procedure()` uses `E:/dev/dave/skygfx_plus_expIV:164` and `tools/_archive` on that foreign path `:232`; `moon` maps to `memory.py status` `:107-114`. |
| `assets.py` | 2 | KEEP | Consolidates `dff_analyzer`, `dff_extract`, `deep_rw_scan`, `txd_builder`, normalmap/envmap generators; imported by skytool. Docstring advertises `extract`/`extract-txd`/`wheels` subcommands that `main()` does not implement (`assets.py:9-16` vs `:262-293`). |
| `knowledge.py` | 3 | KEEP | Unified knowledge system; imported by skytool and `memory.py:247`. |
| `memory.py` | 4 | KEEP | Unified memory system; imported by skytool. |
| `research.py` | 2 | KEEP | Unified research system; imported by skytool. |
| `release_packager.py` | 2 | KEEP | Referenced `docs/File Inventory.md:263`, merge matrix. `PROJECT_DIR` hardcodes foreign path `:31`. |
| `extract_pdf_info.py` | 2 | KEEP | Listed `docs/File Inventory.md:273`, merge matrix; one-off PDF helper; writes into foreign `OUTPUT_DIR:13`. Requires third-party `PyPDF2`. |
| `gen_compile_commands.py` | 4 | KEEP | Referenced DA8 report + merge matrix; stale message "Run premake5 first" (`:13`) already flagged in DA8 §2. |
| `ini_map.py` | 2 | KEEP | Active INI audit tool (`docs/reports/ini-audit-master.md`, `ini-hardening.md`). New/untracked. |
| `angel_swarm.py` | 3 | KEEP | New swarm dispatcher; referenced `docs/plans/community-scaffold-2026-12-25.md`, `remaster-movement-mantra.md`, `rockstar-parity-master-prompt.md`. |
| `gemini_api.py` | 0 | KEEP-UNREF | New (untracked) direct Gemini CLI, stdlib only, unique; no docs/report yet. Not superseded → keep; flag in §5. |
| `fibrodyslexia.py` | 2 | FLAG-FOREIGN | Desktop TTS assistant app (`tkinter`, `keyboard`, `pyttsx3`, `flask`, `win32com`, `winshell`); unrelated to SkyGFX. Only refs: merge-matrix inventory and its own `.spec`. |
| `ADS_2.0_Assistant.spec` | 1 | FLAG-FOREIGN | PyInstaller spec that bundles `fibrodyslexia.py` (its only ref). |
| `wheel_extractor.cpp` | 3 | KEEP | Native RW SDK wheel extractor; referenced `docs/File Inventory.md:270`, merge matrix, `docs/reports/wheels-extender-merge-plan.md`. |
| `build.bat` | 5 | KEEP-STALE | `cd /d E:\dev(dave)\skygfx_plus_expIV:7`; documented inventory only; DA8 §7 owner-decision archive candidate. Superseded by root `b.bat`. |
| `compile_shaders.bat` | 3 | KEEP-STALE | Same foreign `cd /d` (`:7`); delegates `fast_build.py --shaders` on the wrong tree; stale "68 shaders" comment (`:3-4`, DA8). |
| `obsidian-mcp-wrapper.bat` | 1 | KEEP-STALE | Hardcoded Obsidian API key (`:2`), vault path `E:/dev/...`, absolute user exe path. Security flag (§5). |
| `obsidian-mcp-wrapper.ps1` | 1 | KEEP-STALE | PowerShell twin of the above (same key, `:1-5`). |
| `set_wer_localdumps.reg` | 1 | KEEP | Referenced `docs/reports/wer-localdumps.md`; manual user-import registry helper. |

### 2.2 `tools/asset/`, `tools/race/`, `tools/refs/`, `tools/swarm/`

| script | refs | status | reason |
|---|---|---|---|
| `asset/list_xarchive.py` | 9 | KEEP | W08 read-only RPF3/XISO lister; referenced by plan + many reports; imported/depended on by `race/import_xarchive.py`. |
| `asset/convert_texture.py` | 5 | KEEP | W13 DDS/W13TDL01 validator/converter; referenced W13 reports/plan. |
| `asset/beta_provenance.md` | 18 | KEEP | Referenced across asset_packs docs. |
| `race/import_xarchive.py` | 7 | KEEP | R26 race importer; referenced `docs/reports/race-R26-import-tool.md`, plan, other reports. Note: its selftest is an option, not a subcommand (columns printed by argparse are normal commands). |
| `race/mcla_race_convert.py` | 3 | KEEP | Referenced `mcla-race-route-conversion.md`, `mcla-R27-remap.md`, `remap_routes.py:5`. |
| `race/remap_routes.py` | 6 | KEEP | R27 remap; referenced MASTER-TODO, next-lanes, mcla-R27-remap; `selftest` re-run here: 50 passed, 0 failed. |
| `race/mcla_mission_graph.py` | 0 | KEEP-UNREF | New (untracked) mission-XML graph parser; unique functionality (mission graph wiring named as next step at `mcla_race_convert.py:776`); no report yet. Not superseded → keep; flag §5. |
| `refs/scrape_la1992_refs.py` | 0 | KEEP-UNREF | New (untracked) Wikimedia/NARA clean-room reference scraper; unique; no report yet → keep; flag §5. |
| `swarm/bootstrap.py` | 1 | KEEP | Invoked `run.bat`; stale foreign path text (`:36`) and absolute user config path (`:33`). |
| `swarm/SWARM.md`, `dispatch-checklist.md`, `roles.json` | 1-2 each | KEEP | Read by `bootstrap.py` and referenced in swarm docs. |

### 2.3 `tools/_archive/` (23 scripts, all committed; commit `2f962f8` "archive legacy DFF/wheel scripts")

All **KEEP-ARCHIVE**: archived on purpose, and each is referenced by `docs/File Inventory.md`,
the merge-matrix report, an active tool docstring, or `skytool.py`.

| script | refs | superseded by (active) | notes |
|---|---|---|---|
| `cross_reference.py` | 1 | `knowledge.py` | docstring ref in `knowledge.py` |
| `deep_rw_scan.py` | 1 | `assets.py:106-139` | `assets.py` docstring |
| `dff_analyzer.py` | 2 | `assets.py:66-100` | File Inventory, assets.py docstring |
| `dff_extract.py` | **0** | partial (`assets.py` has analyze/scan only) | **not superseded**: it is the only GTA SA IMG v2 extractor; retained in archive (see §3) |
| `doc-ingest.py` | 2 | `research.py` | referenced by `research.py` docstring + `dream-build.py` |
| `dream-build.py` | 2 | `memory.py` | referenced by `memory.py` docstring / cache |
| `gap_detector.py` | 1 | `knowledge.py:384` (`analyze_feature`) | also imported by `skytool.py:232-233` (foreign path) |
| `generate_envmaps.py` | 2 | `assets.py:225-251` | File Inventory + assets.py docstring |
| `generate_normalmap.py` | 1 | `assets.py:201-219` | File Inventory; overlaps `gta_normalmap_gen.py` (both kept) |
| `git-history-dream.py` | 1 | `memory.py:105-112` | docstring ref |
| `gta_normalmap_gen.py` | 2 | `assets.py:201-219` | File Inventory + assets.py docstring |
| `knowledge_graph.py` | 1 | `knowledge.py:316-360` | docstring ref |
| `knowledge_ingest.py` | 1 | `knowledge.py:54-200` | docstring ref |
| `memory-optimize.py` | 2 | `memory.py` | referenced by memory.py + memory-sync.py |
| `memory-startup.py` | 6 | `memory.py` | still named by AGENTS.md "memory-startup" layer text and `.gitignore:80` (root path stale) |
| `memory-sync.py` | 2 | `memory.py` | `memory-bank/memory-init.md` |
| `moon_phase.py` | 1 | `memory.py:65-82` | docstring ref |
| `research_ingest.py` | 1 | `research.py:167-255` | docstring ref |
| `txd_builder.py` | 3 | `assets.py:145-195` | File Inventory, `oe-asset-pipeline.md` |
| `wheel_audit.py` | 1 | `assets.py` docstring (wheels) | File Inventory; hardcoded `E:/games/...` game paths (`:145,151`) |
| `wheel_extractor.py` | 3 | `assets.py` docstring; `wheel_extractor.cpp` | File Inventory, obsidian-vault docs |
| `wheel_pipeline.py` | 2 | `assets.py` docstring | File Inventory, obsidian-vault docs |
| `youtube_scraper.py` | 3 | `research.py:39-190` | research README/pending + research.py docstring |

## 3. Delete candidates and why nothing was deleted

| candidate | refs | why not deleted |
|---|---|---|
| `_archive/dff_extract.py` | 0 (assets.py docstring mentions `dff_extract` by name) | Gate requires zero refs **and** clearly superseded. Its DFF analyzer parts are superseded by `assets.py`, but the IMG v2 extractor (`read_img`) is unique in the repo. Archive retention is intentional. Delete only on owner request. |
| `gemini_api.py` | 0 | New untracked tool, unique capability. Might be in-flight; deleting would destroy uncommitted work. |
| `race/mcla_mission_graph.py` | 0 | New untracked R-lane deliverable; referenced as pending next-step by `mcla_race_convert.py:776`; no report landed yet. Keep. |
| `refs/scrape_la1992_refs.py` | 0 | New untracked tool; unique functionality; no report landed yet. Keep. |
| `tools/build.bat`, `tools/compile_shaders.bat` | 5 / 3 | Superseded by `b.bat` + `fast_build.py` and broken on this tree (foreign `cd`), but referenced by docs/DA8; DA8 §7 already marks them "archive/delete candidates (each needs an owner decision)". Left for that owner decision. |
| `tools/fix_build.py` | 23 | Superseded by `fast_build.py`, but still invoked by `b.bat` and documented; foreign path. Owner decision per DA8 §7. |
| `fibrodyslexia.py` + `ADS_2.0_Assistant.spec` | 2 / 1 | Foreign personal app, not a SkyGFX duplicate; only referenced by each other + merge-matrix inventory. Recommend removal from repo with owner sign-off; not deleted under the zero-ref rule. |
| `_archive/generate_normalmap.py` vs `gta_normalmap_gen.py` | 1 / 2 | Both archived normalmap generators; `gta_normalmap_gen` also reads TXD. Docs still reference both; not zero-ref. |

## 4. Duplicated helper code (cross-file function-name intersections)

AST scan over 46 scripts; same-name functions across **active** files only (archive-vs-active
pairs are the pre-existing consolidation and are expected):

| helper cluster | files | shared names | verdict |
|---|---|---|---|
| MCLA race pack helpers | `race/mcla_race_convert.py`, `race/remap_routes.py` | `eprint` (identical, 2 L), `is_safe_rel_path` (14 L, divergent), `safe_join` (6 L, divergent), `parse_float` (8 L, divergent), `parse_int` (5 vs 8 L) | **MERGE candidate**: extract to `tools/race/_race_common.py`. Bodies have drifted (different error text/limits), so a merge needs a real diff review; both files are active untracked lane outputs, and `remap_routes.py selftest` (50 passed) is the gate. Deferred → not edited here. `eprint` alone is too small to justify a module. |
| RPF3/xarchive helpers | `asset/list_xarchive.py`, `race/import_xarchive.py` | `_read_exact`, `_sanitize_segment` (42 vs 20 L), `_hash_segment` (identical), `_safe_repr_bytes`, `_write_temp`, `parse_rpf3` (197 vs 164 L), `run_selftest`, `cmd_probe`, `_is_within` (import only) | **MERGE candidate (larger)**: shared `tools/asset/rpf3_common.py` or `tools/common/rpf3.py`. Bodies intentionally differ (R26 importer is fail-closed/stricter on names/flags), so extraction must preserve both behaviours. Cross-package import (`race/` → `asset/`) needs a `sys.path` shim; not done. |
| Build trio | `fast_build.py`, `fix_build.py`, `proto.py` | `build`, `deploy`, `compile_single_shader` (`fast_build`/`proto`), partial `main` | **MERGE candidate**: make `fix_build.py` and `proto.py` thin wrappers over `fast_build`. Out of scope here (`fast_build.py` must not be touched; it has uncommitted edits from another lane). Documented. |
| Archive ↔ active unified CLIs | `_archive/*` vs `knowledge.py` / `memory.py` / `research.py` / `assets.py` | ~35 shared names (`fetch_video_data`, `parse_rpf3` n/a, `sync_wiki_articles`, `ingest_url`, `build_txd`, `generate_dream_context`, …) | Already consolidated; archive copies are smaller and intentional. No action. |
| Duplicate archive generators | `_archive/generate_normalmap.py` vs `_archive/gta_normalmap_gen.py` (`generate_normal_map`), `_archive/dream-build.py` vs `_archive/memory-startup.py` (`get_lunar_context`, `get_tier_context`, `moon_phase_days`) | — | Archival overlap only; no action. |

Also common to many CLI scripts (`main()` in 39 files) — argparse boilerplate, not a dedupe
target. No byte-identical files exist under `tools/`.

## 5. Hardening findings (no edits; recommendations only)

### 5.1 Non-stdlib imports (active scripts)

| script | third-party |
|---|---|
| `assets.py` | `PIL`, `numpy` (lazy inside functions) |
| `extract_pdf_info.py` | `PyPDF2` (top-level; fails import if missing) |
| `fast_build.py` | optional `watchdog` (`--watch`) |
| `research.py` | optional `yt_dlp` (YT commands) |
| `fibrodyslexia.py` | `flask`, `keyboard`, `pyttsx3`, `win32com`, `winshell`, also `tkinter` |
| `_archive/memory-startup.py` | `agentmemory` |
| `_archive/doc-ingest.py` | `PyPDF2` |
| `_archive/generate_normalmap.py`, `gta_normalmap_gen.py`, `txd_builder.py` | `PIL`, `numpy` |
| `_archive/research_ingest.py`, `youtube_scraper.py` | `yt_dlp` |

All newer `asset/*`, `race/*`, `refs/*`, `ini_map.py`, `angel_swarm.py`, `gemini_api.py`,
`gen_compile_commands.py`, `skytool.py`, `knowledge.py`, `memory.py`, `proto.py`,
`release_packager.py`, `fix_build.py`, `swarm/bootstrap.py` are stdlib-only (except
`fix_build`/`fast_build` calling external `fxc.exe`/MSBuild through `subprocess`).

### 5.2 Stale / foreign hardcoded paths

| path | sites |
|---|---|
| `E:\dev(dave)\skygfx_plus_expIV` | `fix_build.py:39`, `proto.py:23`, `release_packager.py:31`, `skytool.py:164`, `knowledge.py:21`, `memory.py:27`, `research.py:28`, `extract_pdf_info.py:13`, `build.bat:7`, `compile_shaders.bat:7`, `swarm/bootstrap.py:36`, 11 scripts under `_archive/` |
| `E:/dev(dave)/SKYGFXPLUS_DOCS` | `knowledge.py:23`, `memory.py:30,236`, `skytool.py:206`, `obsidian-mcp-wrapper.*`, `_archive/memory-startup.py:67`, `_archive/memory-sync.py:29`, `_archive/{cross_reference,gap_detector,knowledge_graph,knowledge_ingest}.py` |
| `K:\art\...` (user BYO extraction, expected for race/refs tools) | `race/mcla_race_convert.py`, `race/mcla_mission_graph.py`, `race/remap_routes.py`, `refs/scrape_la1992_refs.py` — documented BYO-local convention, not a bug |
| `C:\Users\aaaaaaaaa\...` | `swarm/bootstrap.py:33`, `obsidian-mcp-wrapper.bat:6`, `obsidian-mcp-wrapper.ps1:5` |

The E: paths are the legacy lineage tree; on this checkout (`C:\Dev\shaisse_hub\skygfx_plus`)
those scripts fail or silently operate on the other tree. `fast_build.py` is already
script-relative and is the canonical driver.

### 5.3 Secret exposure

`tools/obsidian-mcp-wrapper.bat:2` and `tools/obsidian-mcp-wrapper.ps1:1` embed the Obsidian
Local REST API bearer key in plaintext (and `OBSIDIAN_VERIFY_SSL=false`). Recommend rotating
the key and reading it from the environment in one wrapper only; flagged, not modified
(only 1 ref each: `docs/plans/merge-matrix-build-tools.md:259`).

### 5.4 Stale in-script/reference notes

- `skytool.py:107-114`: `moon` dispatches to `memory.py status` rather than lunar status
  (`memory.py format_lunar_status` is used only in `run_memory_procedure`).
- `skytool.py:232-233`: `from gap_detector import FEATURES` over the foreign
  `E:/dev/.../tools/_archive` path.
- `assets.py:9-16` advertises `extract`, `extract-txd`, `wheels` but `main()` lacks them.
- `AGENTS.md:148-164` still documents `python tools/memory-startup.py`; the file lives at
  `tools/_archive/memory-startup.py` (`tools/memory-startup.py` is only a `.gitignore:80` entry).
- `gen_compile_commands.py:13` "Run premake5 first" (already flagged DA8 §6).

## 6. Validation evidence

Command: `for f in $(find tools -name '*.py' -not -path '*__pycache__*' | sort); do python -m py_compile "$f"; done`

| dir | scripts | py_compile |
|---|---|---|
| `tools/` | 15 | 15 pass |
| `tools/asset/` | 2 | 2 pass |
| `tools/race/` | 4 | 4 pass |
| `tools/refs/` | 1 | 1 pass |
| `tools/swarm/` | 1 | 1 pass |
| `tools/_archive/` | 23 | 23 pass |
| **total** | **46** | **46 pass, 0 fail** |

Additional read-only check: `python tools/race/remap_routes.py selftest` → `[selftest] 50 passed, 0 failed`.
(`import_xarchive.py` takes `--selftest` as a flag at `:1571`, not a positional subcommand; it was not re-run.)

No build, deploy, or launch was run. `python -m py_compile` regenerated gitignored
`tools/**/__pycache__/` artifacts (`.gitignore:127-128`).

## 7. Changes

- Added: `docs/reports/tools-dedupe.md` (this report).
- Deleted: none.
- Modified: none under `tools/`. Pre-existing working-tree state observed before the audit
  (not created by this lane): `M tools/fast_build.py`; untracked `tools/angel_swarm.py`,
  `tools/asset/`, `tools/gemini_api.py`, `tools/ini_map.py`, `tools/race/`, `tools/refs/`,
  `tools/set_wer_localdumps.reg`.

## 8. Recommended next actions (owner-gated)

1. **Owner decision on DA8 §7 archive list**: delete or retarget `tools/fix_build.py`,
   `tools/build.bat`, `tools/compile_shaders.bat` (the last two only wrap `fast_build.py` on
   the wrong tree). `b.bat` already covers workflow.
2. **Rotate the Obsidian key** and collapse `obsidian-mcp-wrapper.bat/.ps1` into one
   env-driven wrapper.
3. **Decide on foreign files** `fibrodyslexia.py` + `ADS_2.0_Assistant.spec`: move out of the
   repo or delete.
4. **Land report/refs for the three unreferenced new tools** (`gemini_api.py`,
   `race/mcla_mission_graph.py`, `refs/scrape_la1992_refs.py`) or mark them scratch; do not
   treat them as duplicate.
5. **If a code merge is wanted**: start with `tools/race/_race_common.py` (5 helpers, protected
   by `remap_routes.py selftest`), then `parse_rpf3` sharing between `list_xarchive.py` and
   `import_xarchive.py` only after reconciling their intentionally different fail-closed rules.
6. **Doc hygiene**: `AGENTS.md` memory command path (`tools/memory-startup.py` →
   `tools/_archive/memory-startup.py` or `tools/memory.py`), and point `docs/Build System.md`
   at `fast_build.py` (DA8).

Fix type: dedupe | Duration: 2026-12-26T00:19:00Z-2026-12-26T00:28:00Z | Files: docs/reports/tools-dedupe.md
