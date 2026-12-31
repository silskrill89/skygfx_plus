# Takedown (Burnout 3) -> SA port scaffold analysis

Status: read-only scaffold report. Lane: `doc-writer` (TAKEDOWN-SCAFFOLD). Write scope: this file only.
Snapshot: 2026-12-25 UTC. Source inspected (read-only): `E:\dev(dave)\projects\takedown_decomp` (Burnout 3: Takedown, Xbox -> GTA SA port: CLEO `Burnout_GlobalLeague` + modloader assets + conversion tools).
Companion inputs read first (per dispatch): `docs/plans/mcla-sa-definitive-edition-plan.md`, `docs/reports/larecomp-scaffold-analysis.md` (both in `C:\Dev\shaisse_hub\skygfx_plus`).

Evidence labels: **[TD]** `takedown_decomp` path/size read in this session · **[PLAN]** `mcla-sa-definitive-edition-plan.md` line/section · **[LAR]** `larecomp-scaffold-analysis.md` section · **[INF]** inference from observed files (not runtime-verified) · **[OPEN]** needs runtime or legal confirmation.

## 0. Lane objective + budget

- Objective: inventory the takedown_decomp Burnout->SA port, extract the reusable conversion/deployment/format lessons, and map them to our MCLA-SA Definitive Edition plan lanes (`W08/W13/R26/R27` + world/race data) without touching any source outside this report.
- Budget: one read-only inspection pass over the named takedown_decomp docs/tools/modloader_out/out/memory-bank, then one report write (`docs/reports/takedown-scaffold-analysis.md`). No code/build edits; no game assets copied.

## 1. Inventory (evidence)

### 1.1 Top-level shape [TD]

`E:\dev(dave)\projects\takedown_decomp` top-level (2026-12-25 listing): `.lsai/`, `.mimocode/`, `.sadie/`, `.serena/`, `docs/`, `memory-bank/`, `modloader_out/`, `out/`, `tools/` (no repo-root README observed in the top-level listing; knowledge lives in `docs/` + `memory-bank/`).

### 1.2 Docs (5 files, 36 KB) [TD]

| Path | Size | Role |
|---|---:|---|
| `docs/BURNOUT3_FORMATS.md` | 16,468 B | Master format reference: Xbox disc layout, Criterion RW-fork vs stock RW 3.6, TXD/texture descriptor, `static.dat`/`streamed.dat` model layout, vehicle `.bgv` notes, SA comparison method. |
| `docs/RENDERWARE_VERSIONS.md` | 9,279 B | Version proof (B3 = Criterion fork of RW 3.7.0.2 build 9, stamp `0x1C020009`; SA = stock RW 3.6.0.3 build `0xFFFF`, stamp `0x1803FFFF`); transferability table; Path A/B/C plan. |
| `docs/LIGHTING_REPLICATION.md` | 10,982 B | Probe-backed finding: road "camera brightness pool" is NOT baked vertex radial falloff (Pearson r ~0.005 vs spawn); it is a dynamic camera-following light over a dim 0..128 gray base. Repro options A/B/C. |
| `docs/CLEO_DEPLOYMENT_RULE.md` | 1,869 B | Hard rule: CLEO `.cs` goes ONLY to game-root `CLEO\`; never modloader `cleo\` (double-load). Compile/fix/verify checklist. |
| `docs/BU4NOUT_CHEAT.md` | 1,036 B | `BU4NOUT` cheat = direct race-menu access without driving-school interior (avoids Doherty load). |

### 1.3 Tools (23 Python files, `tools/`) [TD]

| Tool | Size | Role |
|---|---:|---|
| `tools/bo3_txd_extract.py` | 12,832 B | Parse Criterion Xbox texture headers; decode DXT1/3/5, pal8 Morton-swizzled, RGBA32; export PNGs. |
| `tools/bo3_to_txds.py` | 12,652 B | Build SA-loadable RW 3.6.0.3 TXD (stamp `0x1803FFFF`) per track; 32-bit BGRA8888 uncompressed, keyed by original B3 texture names. |
| `tools/bo3_model_extract.py` | 9,588 B | Parse static/streamed track geometry (Xbox vertex stride 0x1C: pos+BGRA+UV; tri-strip/lines) -> OBJ. |
| `tools/bo3_to_dff.py` | 26,151 B | Convert B3 track geometry -> SA RW 3.6.0.3 DFF (`0x1803FFFF` every chunk). Per-submesh geometry, PRELIT (BGRA->RGBA, alpha forced 255), UVs, no normals; vertices rebased to chunk bbox center; line submeshes skipped. |
| `tools/bo3_to_col.py` | 32,673 B | Generate SA collision `.col` per DFF (reads `out/race_manifest/<slug>/chunks.json`). Emits v1 `COLL` (float verts, lossless) because chunk spans exceed COL2/3/4 int16/128 range (+/-255.992 units). |
| `tools/bo3_to_ideipl.py` | 3,414 B | Emit per-track IDE (5-field obj) + IPL (inst, interior 0, identity rotation) into `modloader_out/.../data/`; sequential IDs from 50000; draw dist 600. |
| `tools/bo3_spawn_pick.py` | 6,271 B | Spawn selection / race-manifest support (road-like spawn picking). |
| `tools/bo3_light_probe.py` | 9,452 B | Read-only probe proving vertex color is a flat dim per-surface gray base (no radial pool); feeds LIGHTING_REPLICATION. |
| `tools/bo3_shared_tex.py` | 6,808 B | Shared texture analysis across tracks. |
| `tools/bo3_to_ase.py` | 7,777 B | ASE export path. |
| `tools/bo3_to_max.py` | 5,080 B | 3ds Max-oriented export. |
| `tools/max_writer.py` / `max_ole.py` / `ref_import_max.py` / `test_max_roundtrip.py` | 12,507 / 10,749 / 86,426 / 13,977 B | Max OLE/writer/roundtrip helpers (authoring side). |
| `tools/gen_burnout_cleo.py` | 16,833 B | CLEO script generator (Burnout League menu/teleport/race glue). |
| `tools/cleo_assemble.py` / `cleoasm_halfbaked.py` | 11,291 / 10,041 B | CLEO assembly helpers. |
| `tools/sb4_fix_globals.py` / `sb4_fix_syntax.py` | 3,805 / 3,595 B | Sanny Builder 4 post-compile fixes (global var indices / syntax) + `--verify`. |
| `tools/cmp_bo3_sa_tex.py` / `rw_evidence_scan.py` / `bo3_mat_probe.py` / `bo3_mat_probe2.py` | 16,313 / 5,746 / 3,072 / 1,844 B | Evidence/comparison probes (SA-vs-B3 texture hash/name/perceptual, RW chunk scan, material probes). |

### 1.4 Generated modloader package (`modloader_out/Burnout_GlobalLeague/`, 543 files) [TD]

Layout (matches SA modloader convention per `modloader_out/Burnout_GlobalLeague/README.md`): `data/` (IDE/IPL overrides), `models/` (DFF/TXD/COL), `text/` (GXT/Fxt additions), `cleo/` + `cleo_src/` (gameplay glue + source).

| Component | Count | Evidence |
|---|---:|---|
| Tracks converted (IDE/manifest/spawn rows) | 37 | `out/race_manifest/*/chunks.json` = 37 dirs; `out/race_manifest/spawns.json` = 37 entries (8,043 B); 37 IDE + 37 IPL. |
| TXD | 37 (`burn_<slug>.txd`) | `models/*.txd` = 37; RW 3.6.0.3, `0x1803FFFF`, BGRA8888 uncompressed, original B3 names (`README.md`, `bo3_to_txds.py` header). |
| DFF | 211 (`burn_<slug>_NNN.dff`) | `models/*.dff` = 211; chunked per track (3-11 chunks observed; asc1v1=4). |
| COL | 214 (`*.col`) | `models/*.col` = 214 (>= DFF count; includes per-chunk collision). |
| IDE / IPL | 37 / 37 | `data/*.ide`, `data/*.ipl` = 37 each; IDs 50000..50210 sequential (`ideipl_allocation.json`: `id_base=50000`, `next=50211`, 211 chunk IDs). |
| CLEO runtime + source | 1 + 2 | `cleo/BurnoutLeague.cs` (compiled), `cleo_src/BurnoutLeague.raw.txt`, `cleo_src/BurnoutLeague.txt` (758 lines noted in `memory-bank/activeContext.md`). |
| Race manifest artifacts | 5 top-level JSON + 37 per-track chunk manifests | `out/race_manifest/` holds `spawns.json` (8,043 B), `race_schema.json`, `blips.json` (present), `frontend_coords.json`, `ideipl_allocation.json`, plus `<slug>/chunks.json` per track. `races.json` not present (probe: FileNotFound). |

Sample manifest facts [TD]: `out/race_manifest/asc1v1/chunks.json` = 4 chunks, chunk0 keys `['chunkNo','file','txd','numObjects','numVerts','numTris','bbox','center']`; `ideipl_allocation.json` maps chunk -> sequential object id and per-track IDE/IPL paths (drawDistance 600.0 per `bo3_to_ideipl.py`).

### 1.5 `out/` working artifacts (selected) [TD]

`out/` contains indexes/evidence/exports: `b3_index.json`/`.npz`, `sa_index.json`/`.npz`/`.log`, `bo3_sa_matches.csv` + `bo3_sa_sheet.png`, `track_tex/`, `car_tex/` (vehicle texture PNGs, e.g. `Car1_Muscle1(Palette 1).png`), `frontend/`, `global/`, `max/`, `race_manifest/`, `rw_invest/`, `sa_tex/`, logs (`txds_all.log`, `ideipl.log`, `spawn_all.log`, `ase_all.log`, `max_all.log`).

### 1.6 Memory-bank notes (3 files) [TD]

- `memory-bank/projectBrief.md` (1,012 B): goal = RE B3 (Xbox, Criterion RW fork) and convert to SA-native assets packaged as modloader mod `Burnout_GlobalLeague`.
- `memory-bank/progress.md` (1,273 B): formats RE'd, extract/convert tools built, 37 tracks packaged (37 TXD / 211 DFF / 214 COL / 74 IDE/IPL + manifests/spawns/CLEO). Remaining = in-game validation, CLEO recompile verification, gameplay parity/lighting, optional round-trip/vehicle-prop work, smoke automation.
- `memory-bank/activeContext.md` (2,068 B, 2026-11-15): disk artifacts coherent (37/37, 211 chunks, IDs 50000..50210); CLEO speed-trial countdown/timer enhanced in source (758 lines) but compiled `.cs` stale pending manual Sanny recompile + global fix; key risk = no end-to-end SA runtime test from that environment.

## 2. Extraction / conversion pipeline (what converts, how) [TD]

### 2.1 Source -> SA-native asset chain

`B3 Xbox disc (user-owned) -> parse -> SA RW 3.6 assets + placement + script glue`

1. **Texture extract/decode** (`bo3_txd_extract.py`, `BURNOUT3_FORMATS.md` §4): Criterion `.txd` = 8-byte GtID magic (`00 00 3C 54 81 ED DE BC`) + table (`u64 gtid, u32 texOffset`); Xbox tex header tag `01 00 04 00`, fmt @+0x34 (`0x0C` DXT1 / `0x0E` DXT3 / `0x0F` DXT5 / `0x0B` pal8 / `0x3A` RGBA32), dims @+0x38/+0x3C. DXT not swizzled; pal8 indices Morton-swizzled; palette BGRA, 1..N palettes (shape variants) → exported as `<name>_p2..`.
2. **TXD rebuild for SA** (`bo3_to_txds.py`): re-encodes every texture as uncompressed 32-bit BGRA8888 raster (D3DFMT_A8R8G8B8, rasterType=4, single top mip) inside stock RW 3.6.0.3 TexDictionary (`0x1803FFFF` on every chunk; dict struct `u16 count, u16 deviceID=8`; native struct carries inline 32-byte name/mask — no 0x02/0x06 name plugins, matching real SA TXDs). Keyed by original B3 names for 1:1 reference. Output: `burn_<track>.txd`.
3. **Geometry extract** (`bo3_model_extract.py`, `BURNOUT3_FORMATS.md` §5): `static.dat` container (ver@0, mat/mdl/group/streamed-unit tables) + `streamed.dat` payload. Xbox vertex stride `0x1C` = pos float3 @0, color BGRA @0x10, UV float2 @0x14; faces u16; triFmt `0x6` strip (alternating winding) / `0x2` lines. `bo3_to_dff.collect_submeshes` returns `(submeshes, lods, tex_names)` (confirmed by `bo3_light_probe.py` header).
4. **DFF convert** (`bo3_to_dff.py`): SA geometry layout verified against real PC SA DFFs (single-Struct, colors+texcoords before triangles, bbox after triangles). Format flags `(1<<16)|LIGHT|PRELIT|TEXTURED|POSITIONS = 0x0001002E`. Vertex count = `(faceOffset[0]-vtxOffset)/0x1C` (not brief's formula). B3 vertices shared across submeshes; per-submesh compacted to local list. Color BGRA->RGBA, alpha forced 255 (B3 alpha is a flag, ~77% zero; RGB grayscale baked 0..128 preserved). Tri-strip winding preserved; one SA geometry per B3 submesh, 1 material, material indices -1. Frame identity, parent -1, flags `0x00020003`. Lines (triFmt 0x2) skipped; LODs recorded in manifest but not converted. **Vertices rebased per chunk to bbox center** (critical for placement + COL). Output: `burn_<slug>_NNN.dff` + `out/race_manifest/<slug>/chunks.json`.
5. **Collision** (`bo3_to_col.py`): reads manifest + matching DFF, keeps road-like submeshes, writes one COL per DFF. Deliberate format choice: emits v1 `COLL` (float vertices, lossless) — **not** COL2/3/4 — because B3 chunk local spans far exceed COL2/3/4 fixed-point int16/128 range (measured `burn_asc1v1_000` local span 1636.0 x 2591.9 x 221.0 units; worst half-span 8648.61 over 211 chunks) and COL origin is fixed by the parent model. v1 COLL is SA PC/Xbox loadable (retail `models/coll/peds.col|vehicles.col|weapons.col` are COLL; byte-validated in tool header).
6. **Placement** (`bo3_to_ideipl.py`): per-track IDE + IPL. IDE 5-field obj: `<id> <modelName> <txdName> 0 <drawDistance> 0`. IPL inst: `<id> <modelName> 0 <cx> <cy> <cz> 0 0 0` (interior 0, identity rotation) — placement is chunk bbox center because DFF vertices were rebased to center. IDs sequential from 50000 (above vanilla ~20000), one unique per chunk across all tracks (`id_base=50000, next=50211`). Draw distance 600.0. No COL generation here (v2 in converter is `bo3_to_col.py`).
7. **Race/menu glue** (`gen_burnout_cleo.py`, `cleo_assemble.py`, `sb4_*`): generates Burnout League CLEO (`.cs`) + source; manifest schema (`out/race_manifest/race_schema.json`) defines per-race track_id/chunks/start/checkpoints/laps/reward/spawn_car_id/weather/time_of_day; bake step noted as TODO (`tools/race_bake.py`) to render schema into SB3 source. `BU4NOUT` cheat teleports direct to race menu (no school interior).
8. **Probes/evidence** (`bo3_light_probe.py`, `cmp_bo3_sa_tex.py`, `rw_evidence_scan.py`, `bo3_mat_probe*.py`): verify vertex-color/radial-pool hypothesis, prove B3-vs-SA no-shared-assets, scan RW evidence.

### 2.2 RenderWare version / coordinate / scale handling (transfer contract) [TD]

- **B3 source:** Criterion fork of RW 3.7.0.2, build 9, stream stamp `0x1C020009` (XBE Perforce IDs `//RenderWare/RW36Active/...`, Criterion-only `?QRWPVS`; root chunk types 0x080D/E/F/0x0184/0x0108 — Criterion-exclusive). Containers are GtID-hash `.txd` + `static.dat/streamed.dat/enviro.dat`, not stock RW chunk trees. (BURNOUT3_FORMATS §3, RENDERWARE_VERSIONS §2.)
- **SA target:** stock RW 3.6.0.3, build `0xFFFF`, stream stamp `0x1803FFFF` (all SA DFF roots `Clump 0x0010`, all TXD roots `TexDictionary 0x0016`). (RENDERWARE_VERSIONS §1/§2.)
- **Implication:** same engine family / same 12-byte chunk-header shape, but **different major-minor, different build, different container vocabulary**. B3 `.rws` root types never conflate with SA — a converter can route by root-node id. Asset-level compatibility is zero; concept-level (chunked streams, BGRA/DXT/Morton platform rasters, TexDict/Clump flow) is high. (RENDERWARE_VERSIONS §1/§3.)
- **Coordinates/scale:** B3 vertices are B3-space (Y-up) but `collect_submeshes`/`b3_parse_model` already rotate to SA Z-up (bo3_to_dff header note 2; bo3_light_probe confirms positions are already SA-space and distances invariant). Track bounds example C1_V1 x 210..2384, z -539..2053 (~2 km circuit). Geometry is world-space baked; DFF vertices are then rebased per-chunk to bbox center and the IPL places the chunk at that center (identity rotation) — so world position = IPL center + local vertex. (BURNOUT3_FORMATS §5.4, bo3_to_dff header 10/`bo3_to_ideipl.py`.)
- **Chunk-size/precision guard:** COL uses float v1 `COLL` precisely because per-chunk rebased local extents still overflow COL2/3/4 int16/128 (+/-255.992). (bo3_to_col.py format decision.)

### 2.3 Track / lighting / race-manifest findings [TD]

- **Lighting:** vertex color is grayscale (max |R-G|<=2, |R-B|<=5), whole track under-lit (0..128, mean ~35/128 = 27%). No radial falloff around spawn or centroid (Pearson r=+0.005 linear / +0.021 log; per-surface bins flat). Therefore brightness pool is a dynamic camera/player-following light over a dim static base; vertex alpha is a flag, not AO. Repro options: (A) offline DFF PRELIT rebake `--relight radial` (recommended, no engine code) — formula/CLI sketched but "design only — not yet implemented" in doc; (B) dynamic point light bound to player (no turnkey SA CLEO opcode; needs custom C++/memory hack) — not turnkey; (C) timecyc/weather/time only (global, no camera pool). (LIGHTING_REPLICATION §1-§5, §7.)
- **Race manifest:** `race_schema.json` defines the consumed race shape (track_id, chunks[{id,file,bbox}], start{x,y,z,rz SA heading}, checkpoints[{x,y,z,radius}] last=finish, laps, reward, spawn_car_id, weather, time_of_day). Schema notes checkpoint coords come from B3 track chunk extraction (pipeline), not hand-typed; bake step TODO (`tools/race_bake.py`) to render into SB3 source. `spawns.json` carries 37 entries; per-track `chunks.json` carries chunk bbox/center/verts/tris/file/txd for placement and COL generation.

## 3. CLEO / modloader deployment rules + lessons (relevant to our DLL plugin/data conventions) [TD]

Source: `docs/CLEO_DEPLOYMENT_RULE.md`, `docs/BU4NOUT_CHEAT.md`, `modloader_out/Burnout_GlobalLeague/README.md`, `memory-bank/activeContext.md`.

1. **Root CLEO only for `.cs`.** `.cs` must deploy to game-root `CLEO\` only; NEVER to `modloader/<ModName>/cleo/` (CLEO.asi loads root; putting in both double-loads => duplicate blips/conflicting state/crashes). Checklist: compile `.txt`->`.cs` (Sanny Builder 4.x `--compile --game sa`), run `sb4_fix_globals.py` + `--verify` (must be "no stale globals (OK)"), copy `.cs` to root CLEO only. (CLEO_DEPLOYMENT_RULE.)
2. **Modloader owns data/models/text; not scripts.** Modloader handles `data/`, `models/`, `text/`; `.cs` belongs in root `CLEO/`. README documents the mapping: `data/` = IDE/IPL (and script/data overrides), `models/` = DFF/TXD/COL render+collision assets, `text/` = `.fxt`, `cleo/` = gameplay glue. (CLEO_DEPLOYMENT_RULE table, modloader README.)
3. **Double-load trap is real / packaging drift exists.** The rule was written after a 2026-11-15 violation (agent deployed `.cs` to BOTH root and modloader). The packaged `modloader_out/Burnout_GlobalLeague/cleo/BurnoutLeague.cs` still exists on disk [TD, observed] even though deployment rule forbids modloader `.cs` — a concrete packaging-vs-deploy-layout drift to avoid repeating.
4. **Source-of-truth vs compiled artifact drift.** `activeContext.md` records CLEO source enhanced (758 lines) but compiled `.cs` stale pending manual Sanny recompile + global fix; sanny compile log empty; runtime not revalidated. Lesson: treat generated binaries/scripts as rebuildable artifacts with an explicit verify step.
5. **SA load/grammar constraints are hard.** SA loads only stock RW 3.6.0.3 chunked streams; every chunk carries `0x1803FFFF`. TXD grammar must match real SA (inline 32-byte name/mask, no 0x02/0x06 name plugins; deviceID 8; specific raster fields). COL version must respect SA loader support and geometry range. (modloader README, bo3_to_txds.py, bo3_to_col.py.)
6. **ID/placement discipline.** Object IDs allocated sequentially from 50000 (above vanilla) via a manifest (`ideipl_allocation.json`) — avoids collisions and is auditable. DFF rebased-to-center + IPL center placement keeps visuals/collision aligned.
7. **No end-to-end runtime proof in-environment.** Memory-bank flags "runtime in-game verification in GTA SA is the key remaining proof" (modloader/CLEO load, placement, collision, script flow). All conversion claims here are artifact/format-evidence backed, not in-game proven in this session. [TD]

**Mapping to our DLL plugin/data deployment conventions [INF, grounded in PLAN §7.4/§8.2]:** our plan ships an ASI (DLL) + data packs; no CLEO. The transferable convention is the *separation of roles*: keep deployable runtime (our `skygfx.asi`) distinct from data packs (`asset_packs/`, `race_packs/`, `race_zones/`) and from user-local converted outputs; never duplicate a loadable script/module in two load paths; keep one manifest/audit source of truth for IDs/placements; keep rebuild/verify steps explicit. (PLAN §2 P6/P8, §7.2-§7.4, §8.2.)

## 4. Gaps / weaknesses and how our plan fills them [TD + PLAN]

| Gap / weakness in takedown_decomp (observed) | Evidence [TD] | How our plan fills it [PLAN] |
|---|---|---|
| No DLL/ASI host; race/menu is CLEO-script only (script VM, limited). | `cleo/BurnoutLeague.cs` + `gen_burnout_cleo.py`; no native module. | Native `src/race/*` + `src/world/*` ASI modules (state machine, checkpoints, HUD, AI, rubberband, gate, render) with hook discipline/SEH/state-restore (§8.1, §8.4). |
| Conversion pipeline is manual/scripted per step; no single guarded importer contract for user-owned sources. | Separate `bo3_to_*` tools + logs in `out/`; `race_bake.py` TODO in schema. | P5 tooling plan: clean-room `tools/race/import_xarchive.py` + `tools/asset/list_xarchive.py` / converters, manifest+hash, output only under user dir, synthetic fixtures, no repo assets (§7.2, §10 R26/R27/W08/W13). |
| No in-game runtime validation from env; CLEO compiled artifact stale vs source. | `memory-bank/activeContext.md` blockers/next steps. | Per-lane acceptance + P2/P3/P6 wave checks, soak matrix, receipts, `--fastest`/ASI stat/`[Race]`/`[World]` fault grep (§9, §10 R11/R16/R22/R29, §12). |
| Assets pipeline B3-specific and manual; no generic asset-override/zone streaming layer. | B3-only `bo3_*` converters; modloader drop-in only. | `world_assets` manifest/override-by-name, `world_zones`/`world_stream` on-demand load/unload + VA guard, removable packs, `worldZoneEnable`/`worldAssetPackEnable` off switches (§7.4-§7.5, §8.1 W04/W10). |
| Placement/collision are workable but coarse (identity rotation, COL v1 whole-chunk roadlike only, no full material-bound fidelity). | `bo3_to_ideipl.py` identity rot / drawDist 600; `bo3_to_col.py` roadlike submeshes, v1 COLL. | Our plan stages M0->M3 with go/no-go, VA/collision/streaming proof, one-prop/landmark gate before district work; native race markers/checkpoints own-draw fallback (§7.3, §7.5, §10 W03/W08/W10). |
| Lighting "camera pool" unsolved in-engine (only probe + Option A design). | `LIGHTING_REPLICATION.md` §7 next steps (Option A not implemented). | Remaster/render lane is separate (skygfx_plus PBR/PostFX) and world/race work must not regress it; lighting handled by our render stack / explicit options, not CLEO hack (§1.1, §2). |
| Packaging drift risk (cleo in modloader package vs root-only rule). | CLEO_DEPLOYMENT_RULE violation note + `modloader_out/.../cleo/BurnoutLeague.cs` present. | Explicit deploy layout in plan (ASI + `asset_packs`/`race_packs`/`race_zones`), no duplicated load path; receipts and wave checks (§8.2, §12). |
| Legal/provenance hygiene partial (user-owned B3 disc implied; no explicit redistribution guard in tools beyond practice). | BURNOUT3_FORMATS states "verified against real game bytes" / disc path; no license in inspected top-level. | Hard BYO/local-only/never-commit policy, provenance sheet, clean-room tools, no Rockstar/MCLA/beta binaries, asset-policy report (§2 P5/P7, §7.2/§7.4/§7.6, §14 D12). |

## 5. Mapping table (takedown -> our plan)

| # | takedown feature/tool [TD] | Our plan lane / area [PLAN] | Reuse type | Notes (evidence) |
|---:|---|---|---|---|
| 1 | `bo3_txd_extract.py` + `bo3_to_txds.py` (B3 tex decode -> SA RW 3.6.0.3 TXD, 0x1803FFFF, BGRA8888, original names) | W08 (`tools/asset/list_xarchive.py` spike), W13 (`tools/asset/convert_texture.py`) | methodology / format facts | Proves "decode source -> emit SA-legal RW 3.6 TXD" contract; naming/inline-name/mip rules (`bo3_to_txds.py` header, README). NOT a B3-code drop-in for MCLA RAGE textures. |
| 2 | `bo3_model_extract.py` + `bo3_to_dff.py` (static/streamed parse, tri-strip winding, PRELIT BGRA->RGBA, rebased-per-chunk, SA geometry layout) | W08 (one-prop/landmark feasibility), W13 (`convert_mesh.py` report-first) | methodology / format facts | Chunk-rebase + bbox-center placement + prelit-alpha-flag lesson (`bo3_to_dff.py` header 1-11). MCLA source is RAGE (not B3 RW fork) so only the SA-side DFF invariants transfer. |
| 3 | `bo3_to_col.py` (v1 `COLL` float, range-limit analysis vs COL2/3/4 int16/128) | W13 / M3 collision stub list; world prototype W10 | methodology / format facts | Range proof (1636x2591.9x221 span; worst half-span 8648.61) is directly reusable as the collision-format decision rule for any large converted chunk. |
| 4 | `bo3_to_ideipl.py` + `ideipl_allocation.json` (IDE/IPL emit, ID base 50000, center placement, drawDist) | W07 (SA district IDE/IPL data/anchors), W13 (`ipl_ide_gen.py`) | methodology (re-author) | Reuse the ID-allocation manifest + center-rebase placement pattern; regenerate IDs/names for our packs, never copy B3 IDs blindly. |
| 5 | `out/race_manifest/race_schema.json` + `spawns.json` + per-track `chunks.json` (track_id/chunks/bbox/center/start/checkpoints/laps/reward/weather/time) | R01 (race data spec/parser), R28 (route packs), R26/R27 (import/remap) | format facts / provenance | Schema fields map cleanly onto our `.race`/route needs (start/checkpoints/bbox/center/reward/weather/time) but our authoritative format is R01 text/INI-like (`PLAN §5.8`); treat as reference, not schema import. |
| 6 | `bo3_spawn_pick.py` + `bo3_light_probe.py` (spawn/roadlike selection; evidence probe method) | W07 (route anchors), R28 (authored routes), R06/R08 (checkpoint/route validation) | methodology | "Probe first, then codify" pattern (Pearson/radius/bin evidence) is reusable for route/lighting/placement validation. |
| 7 | `CLEO_DEPLOYMENT_RULE.md` + `gen_burnout_cleo.py`/`sb4_fix_globals.py` (root-only deploy, compile/fix/verify checklist, no double-load) | §8.2/§12 deploy discipline; W04/W10 pack load/absence rules (analogous) | methodology / provenance | Direct analogue: one load path, one artifact, explicit verify step, no duplicate deployment. We ship ASI+data (no CLEO) but keep the same discipline. |
| 8 | `modloader_out/Burnout_GlobalLeague/` package layout (data/models/text/cleo_src separation) + `README.md` | `asset_packs/` + `race_packs/` + `race_zones/` layout (§7.4, §8.2) | methodology | Clean separation of models/data/text/source; also shows the drift to avoid (`cleo/` packaged despite root-only rule). |
| 9 | `BURNOUT3_FORMATS.md` / `RENDERWARE_VERSIONS.md` (RW 3.7.0.2 fork vs SA 3.6.0.3 `0x1803FFFF`, chunk/container contract) | W03 (world spike), W08/W13 (converter feasibility), `AGENTS.md` RW 3.6 constraints | format facts | Confirms SA-side target stamp/layout we must emit; also confirms source-engine/version differences make "drop-in" impossible (same lesson as LARecomp RAGE!=RW, `PLAN §4`/`LAR §1`). |
| 10 | `LIGHTING_REPLICATION.md` (camera brightness pool = dynamic light; static PRELIT rebake option A) | remaster/render backlog (skygfx_plus), W12 polish tracker; optional DFF prelit pass in W13 | methodology / excluded-runtime-hack | Reuse the measurement method and Option-A-offline-rebake idea; exclude Option B memory-hack/turnkey-cleo-light claim for our runtime (no turnkey opcode; engine-version-fragile) [TD]. |

## 6. Licence / provenance (clean-room facts only)

- **Observed:** takedown_decomp is a reverse-engineering/conversion workspace; docs state formats were "verified against real game bytes by the tools in `tools/`" and reference a local Burnout 3 disc path (`BURNOUT3_FORMATS.md` header, `bo3_to_txds.py` GAME path). No `LICENSE` file was observed in the top-level listing [TD]. Memory-bank states "no end-to-end SA runtime test..." and treats outputs as generated artifacts.
- **B3 game data / assets:** Burnout 3: Takedown is Criterion/EA property; Xbox disc data, original textures/models/audio, and any extracted game bytes stay **user-local** and must not be committed, mirrored, or redistributed. The modloader_out package contains converted derivatives of B3 track assets (TXD/DFF/COL/IDE/IPL) — treat as **user-local build output**, not repo-shippable source. [INF]
- **GTA SA assets:** SA original DFF/TXD/IPL/IDE/COL are Rockstar property; no Rockstar assets in repo. (PLAN §2 P5/P7.)
- **RW version evidence (citable fact):** B3 uses Criterion fork of RW 3.7.0.2 build 9 (`0x1C020009`, XBE Perforce IDs); SA uses stock RW 3.6.0.3 build `0xFFFF` (`0x1803FFFF`). (RENDERWARE_VERSIONS §1-§2.)
- **Tools/code provenance:** takedown_decomp tool code has no visible licence in the inspected root; do **not** copy code into skygfx_plus. Reuse only format facts / methodology re-stated in this report or re-derived from public RW/SA format knowledge. (mirrors LARecomp/CodeX clean-room rule: PLAN §4, §14 D1; LAR §2.)
- **Our plan policy alignment:** BYO, local-only conversion outputs, no asset bytes in repo/release ASI, provenance sheet per imported/restored item, clean-room importer/converter tooling. (PLAN §7.2/§7.4/§14 D12.)

## 7. Recommended next actions (W-lane conversion tooling + race track ingestion)

1. **W08 (first):** build `tools/asset/list_xarchive.py` as a clean-room, read-only lister for *MCLA* user-owned archives (RPF3/XMEM TOC walk + hash names/sizes only) — same "probe/index before convert" discipline as takedown's `b3_index`/manifest-first flow, but for MCLA formats and with no extracted bytes written to repo. Output: tune list, `game/Race/*` localisation inventory, sector names/AABBs, road-material names. (PLAN §10 W08; LAR §8/§9.3.)
2. **W03/W07 anchor table before conversion:** define SA-district anchor points / coordinate remap table (scale/rotation/offset) the way takedown anchored chunks by bbox center; record in a manifest (`remap_table.ini` / zone manifest) before any mesh import. (PLAN §10 W03/W07/R27.)
3. **W13 texture-first, mesh report-first:** reuse takedown's *SA-target invariants* when writing converters: emit RW 3.6.0.3 `0x1803FFFF`; TXD inline 32-byte name/mask, deviceID 8, explicit raster format; DFF PRELIT/UV/flags verified against real SA DFFs; COL = v1 `COLL` float unless a measured span proves COL2/3/4 safe. Do **not** reuse B3 parser code — MCLA source is RAGE (RPF3/RSC5/XTD/XCT), not Criterion RW. (takedown `bo3_to_txds.py`/`bo3_to_dff.py`/`bo3_to_col.py` headers; LAR §8.)
4. **ID/placement manifest discipline:** adopt takedown's `ideipl_allocation.json` pattern for any W07/W10 zone objects (stable sequential IDs above vanilla, per-object center/extent, auditable JSON). Keep one allocator source of truth.
5. **R27 remap + R01 schema:** treat takedown `race_schema.json` as field-reference only; author our canonical text schema in R01 and make R27 emit that schema (start/checkpoints/radius/laps/reward/weather/time/heading map 1:1). Keep `races.json`/bake step explicit (takedown left bake TODO).
6. **One-prop gate (M3):** replicate takedown's "one track/chunk end-to-end" proof, but for MCLA: one cherry-picked prop/landmark -> texture + DFF + COL(v1) + IDE/IPL + manifest row, loaded as a race-only zone; measure VA/streaming/collision before any district. (PLAN §7.5 M3, §10 W08/W10.)
7. **Deployment/layout guard:** keep `.asi` + `asset_packs/`/`race_packs/`/`race_zones/` single-path (no duplicate load locations); add a packaging check that flags dual-deployed loadable artifacts (the CLEO double-load lesson). (CLEO_DEPLOYMENT_RULE; PLAN §8.2.)
8. **Can MCLA district conversion borrow bo3 IDE/IPL/DFF/TXD writer helpers?** — **Borrow the SA-native writer *rules*, not the B3-specific code.** Yes to reusing the invariants/structure: RW 3.6.0.3 stamp `0x1803FFFF`, SA DFF single-Struct layout/order/flags, TXD native-struct grammar, COL v1 range rule, IDE/IPL field shape, bbox-center rebase+placement, ID-allocation manifest. No to copying takedown Python into `tools/asset/` as-is, because (a) no licence observed in takedown root [OPEN], (b) parsers are B3-container-specific (GtID TXD, static.dat/streamed.dat) while MCLA is RAGE (RPF3/RSC5/XTD/XCT), (c) our plan requires clean-room tools with synthetic fixtures and no LARecomp/CodeX code (PLAN §7.2, §14 D1; LAR §2). Safe path: write fresh SA-native writers in `tools/asset/` from public RW/SA format facts + these verified invariants.

## 8. Top-8 reusable lessons

1. **SA-target invariants are non-negotiable:** emit RW 3.6.0.3 `0x1803FFFF` on every chunk; match real SA TXD/DFF grammar (inline names, deviceID 8, geometry struct order/flags) or the game won't load. [TD: bo3_to_txds.py, bo3_to_dff.py, README]
2. **Rebase geometry to chunk center; place by IPL center; keep collision in the same local space.** This solved world-space placement cleanly for 211 chunks. [TD: bo3_to_dff.py, bo3_to_ideipl.py]
3. **Pick collision format by measured span, not habit:** COL2/3/4 int16/128 overflowed real chunk extents (8648.61 half-span); v1 `COLL` float was required and SA-loadable. [TD: bo3_to_col.py]
4. **Probe before assuming (lighting):** vertex "brightness pool" was not baked radial data (r~0.005) but a dynamic light; evidence prevented a wrong bake. [TD: LIGHTING_REPLICATION.md, bo3_light_probe.py]
5. **Manifest-first pipeline:** per-track chunk manifest (bbox/center/verts/tris/file/txd) + ID allocation JSON made DFF/COL/IDE/IPL generation deterministic and auditable. [TD: out/race_manifest/*, ideipl_allocation.json]
6. **One load path, one artifact, explicit verify:** root-CLEO-only rule + compile/fix/--verify checklist; double-load caused real breakage; source-vs-compiled drift was tracked. [TD: CLEO_DEPLOYMENT_RULE.md, activeContext.md]
7. **Separate source, generated, and deploy layouts:** `tools/` + `out/` + `modloader_out/` separation is good; but packaging drift (cleo inside modloader_out despite rule) shows deploy packaging needs an automated guard. [TD]
8. **Conversion is feasible when format contract is proven, but runtime proof is the real gate:** 37 tracks/211 chunks converted on disk, yet in-game validation remained the key blocker. [TD: memory-bank/progress.md, activeContext.md]

## 9. 10-row mapping table (condensed)

| # | Takedown item | Plan lane | Reuse | Why |
|---:|---|---|---|---|
| 1 | `bo3_to_txds.py` SA TXD writer rules | W13 `convert_texture.py` | format facts | RW 3.6.0.3 TXD grammar/naming. |
| 2 | `bo3_to_dff.py` SA DFF writer rules | W13 `convert_mesh.py` (report-first) | format facts | SA geometry layout/flags/prelit/rebase. |
| 3 | `bo3_to_col.py` COLL v1 range rule | W10/W13 collision | methodology | Measured-span-driven format choice. |
| 4 | `bo3_to_ideipl.py` + `ideipl_allocation.json` | W07/W13 `ipl_ide_gen.py` | methodology | ID manifest + center placement. |
| 5 | `race_schema.json` + `spawns.json` + `chunks.json` | R01/R26/R27/R28 | format facts/provenance | Field reference for route/checkpoint/bbox/start. |
| 6 | `bo3_light_probe.py` evidence method | W03/W12/R06 | methodology | Probe-before-bake; radial-pool disproved. |
| 7 | `CLEO_DEPLOYMENT_RULE.md` + sb4 verify flow | §8.2 deploy / CI guard | methodology | Single load path + explicit verify. |
| 8 | `modloader_out` package layout | `asset_packs`/`race_packs`/`race_zones` | methodology | Role-separated deploy layout; avoid drift. |
| 9 | `RENDERWARE_VERSIONS.md` (RW 3.7.0.2 vs 3.6.0.3) | W03/W08 | format facts | Confirms SA target stamp; source!=target. |
| 10 | B3 disc assets / modloader_out binaries / CLEO .cs | none (never copy) | excluded-binary | User-local copyrighted/build artifacts; no repo copy. |
