# Rockstar-Parity Master Prompt & Program — extending everything to current-stage parity

Date: 2026-12-25 · Lane: docs (this file is the only write) · Project: `C:\Dev\shaisse_hub\skygfx_plus`
Status: **program charter + reusable prompt** — no source edits, no build, no game run. Every
present-tree claim cites `file:line` re-verified in this lane (2026-12-25 ~17:30Z, §7); anything
without runtime proof is marked **[UNVERIFIED]**.

Goal (user directive, verbatim): *"tahs teh proimpt for getting everythign else estende to parity
of rockstar currnet stage, we want to matrch the game to be on par with rest as if tall the games
were reunnign togheter at once now with rockstar caomcablityt"* → deliver the prompt that extends
EVERYTHING (rendering, UX, compatibility, stability, docs) to the parity test in §1.

---

## 0. How to use

- Every future lane (docs / fix / verification / free-angel) is prefixed with **§1 verbatim** and
  then the matching template from **§5**.
- The scorecards in **§3** are the measured gap; **§4** turns the gaps into the P0→P4 ladder.
- **§6** is the operating governance (tiers, trinity, continuity, no-hubris, hardware gate).

---

## 1. The Prompt (prefix block — ~24 lines, reusable verbatim)

```text
ROCKSTAR-PARITY MANDATE — prefix for every lane in skygfx_plus
Goal: bring skygfx_plus to "Rockstar current stage" parity — GTA San Andreas Remastered as the
companion classic shipping inside the GTA VI launch bundle: same design system, same rendering
expectations, same UX shell, same stability/perf bar, zero third-party branding.
The test: "as if all the games were running together at once now, with Rockstar compatibility."
  Every title (III, VC, SA, LCS, VCS, IV, V, current) must read as one runtime: one pipeline
  enum, one preset/config/migration contract, one menu grammar, one log of receipts.
Zero branding: no third-party/vendor/engine/tool/model name in any player-visible string (title,
menu, HUD, tooltip, helper footer). Reference names live in docs/code comments only.
Hardware + spec gate: upgrade only when hardware_supports(feature) (runtime D3DCAPS9 probe) AND
spec_matches(abstract_contract) (passes, L1/L2/L3 state layers, receipts, tiers). D3D9.0c / SM3.0
is the ceiling; forward+ and newer ideas are gated downgrades into that envelope for old titles,
never faked. Nothing upgrades on an unprobed device; no depth-dependent default without a depth
source. Whatever the hardware outlines, that IS the limit.
Receipts or it didn't happen: every change lands with key + default + gate + throttled receipt tag
+ a named test/read line. Static green != runtime proof: label FIXED-UNVERIFIED until a game run
reads the tag; write [UNVERIFIED] wherever no run exists. Never invent a code claim — cite file:line.
Hardening is part of done: leak/refcount/fault-cleanup pass (native-menu ch 18 checklist); no heap
in hooks/draw; SEH-fence untrusted calls; COM release by owner; state only via single writers
(pipeL3Set, pipeUploadPBR); legacyFaithful=1 still reproduces vanilla.
Scope is sacred: write only the lane's named files; single writer per shared file; quiet window on
shared surfaces; build `python tools/fast_build.py --fastest` (or --shaders/--check-shaders) and
report exit code, ASI bytes+mtime, receipt grep, rollback point. Never run premake5.lua.
Output: result first; changes by file; checks with commands/results/skips; gaps flagged.
```

---

## 2. What "Rockstar current stage" means for this remaster

The parity reference is **not** a screenshot of a trailer (mantra A2: no marketing-driven feature
cloning, `remaster-movement-mantra.md:65`). It is the bundle behaviour: SA Remastered running
inside the same Rockstar runtime as current titles, sharing one design system and one
compatibility layer.

| Axis | Reference (current stage) | What it commits to here | Grounding |
|---|---|---|---|
| **Design system** | One shell — typography, colours, grid, helper footer, sounds, no fade | Native SA menu uses the frozen vanilla art contract (`SKYGFX PLUS` title, colours, x=600 right column, instant selection, no animation); options live in the game's own menu | `native-menu-perfection-plan.md:305-340`; mantra A7 `:70` |
| **Rendering expectations** | RAGE-class decision list (PBR/IBL, shadows, SSAO, tonemap/grade, bloom/DOF/lens, god rays/fog, water, sky, radiosity, SSS, particles/foliage, motion blur) | Each item either shipped behind a key + gate + receipt, or recorded as a measured gap; downgraded into SM3.0 through CE→Atom→RAGE order | `upgrade-ladder.md:15-44`; `dx9-connector-scaffold.md:175-198` |
| **Runtime compatibility** | "all the games running together at once": SA + VC + III + LCS/VCS + IV + V + current | One `Pipeline` enum (6 values, incl. `PIPELINE_GTA5`), one preset table (17 presets incl. `Vanilla`, `Vanilla+QoL`), one migration/alias contract | `src/skygfx.h:224-232`; `src/core/presets_table.cpp:4-23` |
| **UX shell** | Options editable, persistent, honest; no second settings store | Native menu (29 sections / 57 pages / 361 rows static parse) + ImGui overlay as full-editor fallback | `next-lanes.md:10-17`; ch 1 `:142-151` |
| **Stability / perf bar** | Ships: no crash classes open, no log flood, frame budget met | 26 hardening reports (static), 16 MB log cap, watchdog, FPS readings; **runtime proof unrun** | `next-lanes.md:180-183`; `MASTER-TODO.md:40-42` |
| **Compatibility layer** | Shared runtime: one connector, one contract | DX9.0c LEGO connector (state → shader loader → ambient/lights/IBL → include library); O3DE D3D9 as first second host | `dx9-connector-scaffold.md:67-85`; `community-scaffold-2026-12-25.md:12-21` |
| **Zero branding** | Player sees Rockstar's game, not the mod stack's vendors | De-brand pass landed (drawn strings only); engine/model names stay in docs/comments | `native-menu-debrand.md:1-11` |

**Honest boundary:** no GTA VI source, screenshot study or look plan exists in the tree —
`docs/reports/gta6-menu-visual-research.md` and `docs/plans/gta6-look-menu-rearrangement-plan.md`
are **absent** (find: 0 hits) and `grep -rln "GTA VI|GTA 6|GTA6"` over `docs/` returns 0 files.
Current-stage parity is therefore measured against what is in-tree: the frozen SA vanilla art
contract (§3b), the RAGE survey ladder (§3a), the 17-preset compatibility table (§3c), and the
runtime receipts (§3d). Authoring the GTA VI look study is **gap P4-1** (§4).

---

## 3. Parity pillars + measurable scorecards

Legend: **S** = static/source-verified · **B** = build-verified · **U** = runtime-verified ·
**[UNVERIFIED]** = no game run exists (true for every runtime column today, `next-lanes.md:17-18`).

### (a) Rendering parity

| Capability | Current state (evidence) | Parity target | Status |
|---|---|---|---|
| PBR core (GGX/Smith/Schlick/cloud shadow) | `PBR_Common.hlsl` include; PBR pipes for building/vehicle/ped (`skygfx.h:226`) | RAGE-class BRDF on every asset class | S ✅ / U [UNVERIFIED] |
| IBL / reflections | `g_iblTex` cubemap on s3 (`dx9:59`), `postfx_ibl.cpp` | Env + IBL on all reflective surfaces | S / U [UNVERIFIED] |
| **SSR** (screen-space reflections) | **No SSR key in `src/skygfx.h` (grep `ssrEnable|SSR` = 0)**; reflections are env/IBL/mirror only | SSR or explicit "not in DX9 budget" decision | **GAP** |
| Shadows / sun shadow map | `shadowMode` 0/1/2/3 (`skygfx.h:976`), `shadowContractEnable` (`:862`), `sunShadowEnable` (`:1031`), bias model (`:1045`); contract default OFF; bias columns 30/31/`SC_COUNT`=32 (`statecontract.h:125-128` per `MASTER-TODO.md:139`); M1 wired (`MASTER-TODO.md:138`) | Cascade/map shadows with contract + bias proven in-game | S / B / U [UNVERIFIED] (MP5-MP7) |
| SSAO + temporal SSAO | `ssaoEnable` (`:429`), `ssaoTemporalEnable` (`:436`), `postfx_ssao*.cpp`, `SSAO*.hlsl` | Stable AO, no flicker/speckle | S / U [UNVERIFIED] |
| SMAA / temporal AA | `smaaEnable` (`:447`), `postfx_smaa*.cpp`, `postfx_temporal.cpp` | Clean edges, no Im2D crash class | S / U [UNVERIFIED] (0x7F9A3C open, `MASTER-TODO.md:168`) |
| Tonemap / grade / IV grade | `tonemapOperator` 0..5 (GT7 at 5) + auto-exposure (`:779-802`), `ivGradeEnable` (`:311,:497`), `postfx_ivgrade*.cpp` | One grade chain, IV look as ordinary preset | S / U [UNVERIFIED] |
| Bloom / DOF / CA / grain / vignette | `bloomEnable` (`:931`), `dofEnable` (`:925`), lens CA (`:579`), `grainEnable` (`:655`), vignette (`:568`) | Each keyed, bounded, whiteout-free | S / U [UNVERIFIED] (whiteout OPEN, `master-findings-map.md:27`) |
| God rays / sun shafts / height fog | `godRaysExposure` (`:671`), `heightFogEnable` (`:662`), `postfx_atmos.cpp` | Sun shafts exposed + bounded | S / B / U [UNVERIFIED] |
| Water | `waterParallaxEnable` (`:584`), 4 styles × 4 tiers (`water_profile.cpp`, `pfx:77`), water TUs | Water on every tier | S / U [UNVERIFIED] |
| Sky / day-night | `weather_*.cpp`, cloud keys (`:531-540`), cloud fixes (`:865-870`), `postfx_colorcycle.cpp` | Dusk/night consistent across pipes | S / U [UNVERIFIED] |
| Radiosity + AO-gated | `radiosityEnable` (`:652`), `radiosityAO` (`:653`), `postfx_radiosity*.cpp` | Indirect light shipped | S / U [UNVERIFIED] |
| SSS (material + post) | `sssEnable` (`:422`), `sssPostProcessEnable` (`:463`), skin/hair/veg strengths (`:479-493`) | Skin/veg translucency | S / U [UNVERIFIED] |
| Particles / corona / sprites | `particles_gpu.cpp`, `spriteFlushShield.cpp`, `coronaShield.cpp` | No sparkle dots / cloud band | S / **residual GAP** (`master-findings-map.md:111`) |
| Foliage / wind / grass | `treeWind` (`:901`), `treeAlphaMipBoost` (`:903`), `ededWindEnable` (`:913`), `grassInstancing` (`:889`) | No canopy speckle, wind gated | S / U [UNVERIFIED] (MP4) |
| Motion blur | `motionBlurEnable` + 4 params (`:453-457`), `postfx_temporal.cpp` | No heavy smear | S / U [UNVERIFIED] (class J) |
| Frame pacing / FPS budget | Last run: 30–96 FPS typical, heavy 6–18 (`next-lanes.md:180-183`); **no frame limiter / no budget number** | "Heavy scene ≥ 30" target + measurement harness | **GAP** (measurement) |
| Forward+ | Building-only gated (`dx9:312,350`), depth source deferred (`MASTER-TODO.md:178-180`) | Forward+ widened only after probe + tiers | **BLOCKED** by depth decision |

### (b) UX / IA parity

| Capability | Current state (evidence) | Parity target | Status |
|---|---|---|---|
| 29-section native menu | 29 sections (28 + Shields), 57 section pages, 361 rows static parse (plan said 363/318); GTA IV 22 rows; deployed ASI 3,045,888 B @ 2026-12-25 16:59:12Z sha256 `331448be…66c113` (`next-lanes.md:5-24`) | Every ImGui option reachable in native pages | S / B / **U unrun** (row 100) |
| GTA VI look restyle plan | **Absent from disk** (no `gta6-*` file; no GTA VI mention in `docs/`) | One authored restyle plan derived from ch 5 art contract | **GAP P4-1** |
| Art contract frozen | Colours/title/grid/helper/sounds/no-fade exact constants (`native-menu-perfection-plan.md:305-340`); title `SKYGFX PLUS` (`next-lanes.md:13-14`) | Byte-faithful vanilla feel | S ✅ |
| Presets | 17 presets (`presets_table.cpp:4-23`): III/VC/SA/LCS/VCS/IV/`Best PC`/`skygfxplusultramaxdeluxe`/`Vanilla`/`Vanilla+QoL`; `[Preset] applied=` receipt (`presets.cpp:90`) | Preset apply/round-trip proven | S / U [UNVERIFIED] (MP1) |
| Zero branding | De-brand pass on drawn strings (`native-menu-debrand.md:1-11`); `Forward+` `+` glyph still renders artifact (row 105) | No third-party/engine names, no artifact glyphs | S / **residual GAP** (row 105) |
| Residuals | Rows 102–111: step diffs `MenuCore_StepFor`, `kKeyDefaults` gaps, `RowNeedsRestart` 3 keys, Vegetation desc, page-map/history-map/parity/polish rewrites, `a1_golden`, commit (`next-lanes.md:1295-1304`) | 0 residual rows | **GAP** S |

### (c) Compatibility parity ("all games running together")

| Capability | Current state (evidence) | Parity target | Status |
|---|---|---|---|
| Pipeline enum | 6 values: `PIPELINE_PBR, PS2, XBOX, MOBILE, GTAIV, GTA5` (`src/skygfx.h:224-232`) | One enum, no hidden mode | S ✅ |
| Preset/config/migration contract | `gamePreset` + `[PresetOwn]`; `[GTAIV]` aliases `ADD_IF_MISSING` (`master-findings-map.md:17-18`); IV is an ordinary preset row (`master-findings-map.md:104`) | Legacy INI migrates without shadowing presets | S / U [UNVERIFIED] |
| `legacyFaithful` vanilla path | Default 0; in-memory only; 81 non-EXACT rows, 76 gated (`legacy-faithful-plan.md:32-66`); `applyLegacyFaithfulOverrides` (`main_config.cpp:903,:2880,:940-960`) | `legacyFaithful=1` reproduces vanilla on every pipe | S / U [UNVERIFIED] (per-gate receipt unrun) |
| DX9.0c connector | Swap units post-split: `pipeline_state` 1445 L, `pipeline_shaders` 321 L, `pipeline_ambient` 510 L, `pipeline_lights` 156 L, `pipeline_ibl` 47 L, `pipeline_transform` 444 L, `pipelinecommon` 156 L (`dx9:71-85`) | Host mounts state→loader→ambient/lights/IBL→includes | S / host mount **unstarted** |
| O3DE bridge | Field survey owed; no source maps exports to O3DE RHI (`dx9:336-339`, Q5 `:336-339`) | S4 host-mount proof | **GAP** (S4 unstarted) |
| Interop with other ASIs | `Renewed120.asi` VEH AV root-caused external, mitigation `CutsceneSkeleton=0` (`MASTER-TODO.md:171`; row 79 run pending); SilentPatch double-hook sites noted (`MASTER-TODO.md:539`); **modloader/CLEO interop: no matrix** | Per-ASI compatibility matrix (Renewed, SilentPatch, CLEO, modloader) | S partial / **GAP** (matrix) |
| Non-PBR parity harness | PS2/Xbox/PC/IV non-PBR config (`legacy-faithful-plan.md` §3, `dx9:311`) | Every preset passes parity harness | S |

### (d) Stability / perf parity

| Capability | Current state (evidence) | Parity target | Status |
|---|---|---|---|
| Hardening suite | 22 `leak-audit-*.md` + 3 `hardening-*.md` + `water-const-reuse-fix.md` = 26 reports, static+compile only (`next-lanes.md:29-33`) | Runtime leak/refcount observation | S ✅ / **U [UNVERIFIED]** (MP11/12) |
| Crash/watchdog/logging | 16 MB cap + `[LogVol]` + archive, `[HANG] eip/top=`, focus/fault suppression (`next-lanes.md:503-507`); `0x7F9A3C` and `0x465F3F` open, owner unknown (`MASTER-TODO.md:168-169`); 47 dumps at 12-23 run (`MASTER-TODO.md:171`) | Zero open crash classes across a soak run | S / **2 crash classes OPEN** |
| Open defect classes | sparkle dots residual (`master-findings-map.md:111`); whiteout OPEN-instrumented (`:27`); LSPD body PARTIAL build-only (`:23`); ped gray / IV crash / class B/C/D/G/G2/H/J/K/L/M/N/O all FIXED-UNVERIFIED (`:17-33`) | Every class VERIFIED by a log/visual read | **GAP** (MP1-MP14) |
| FPS | 30–96 typical, heavy 6–18 (`next-lanes.md:180-183`); log flood 54.6 MB/9.3 min, ~710 lines/s, 11 FPS fixed-unverified (`master-findings-map.md:30`) | Measured budget, no log flood | **GAP** (MP11) |
| Fault cleanup baseline | ch 18 12-point checklist mandatory for every lane (`native-menu-perfection-plan.md:1010-1057`) | Adopted by all future lanes (§5) | S ✅ |

### (e) Docs / data parity

| Capability | Current state (evidence) | Parity target | Status |
|---|---|---|---|
| Ledgers | `master-findings-map.md` (defects A-O + open §5), `MASTER-TODO.md` (§1 programs + §2 regressions), `next-lanes.md` (111 rows, 46 done, 65 open, `:25-26`), `overnight-queue.md` (66 rows) | One truth per claim, refreshed per wave | S ✅ |
| Receipts / runtime evidence | **No receipt is runtime-observed** (`dx9:327`); MP1-MP14 unrun (`morning-probe-checklist.md:55-76`) | S0 receipt-presence sweep on SA | **TOP GAP** |
| Quantitative scaffold | Counts inventory: 11 surfaces, 81 rows, 34 postfx role TUs, 89 shader resources, 96/0 CSOs, 113/0 check, 7 over-512 shaders (`dx9:273-295`) | Numbers kept current per wave | S ✅ (slot list disputed, `dx9:322-326`) |
| Documentation debt | 186 parsed-but-undocumented INI keys (`dx9:287`); rows 93-95, 107-109 docs rewrites | 0 doc debt rows | **GAP** S |

---

## 4. Gap list & phased ladder (P0 → P4)

Gap list (built from §3 scorecards): **G1** runtime truth absent (rows 100-101, MP1-MP14, S0);
**G2** docs/static residuals (rows 102-111, 93-95); **G3** open defects (sparkle residual, whiteout,
LSPD body, crash classes 0x7F9A3C/0x465F3F); **G4** perf budget unmeasured; **G5** no SSR decision;
**G6** forward+ blocked on depth; **G7** O3DE host field survey; **G8** no ASI interop matrix;
**G9** no GTA VI look study; **G10** branding/glyph residual; **G11** `legacyFaithful` runtime parity receipt;
**G12** disputed shader-slot list.

| Phase | Scope (gaps) | Exit gate / receipt | Row / anchor refs |
|---|---|---|---|
| **P0 — Runtime truth** | G1, G4: run user test script + receipt grep; screenshots; MP1-MP14 (IV preset, class G arms, tree alpha, shadow bias/contract, sunShadow, block-grid, white capture, Renewed gate, log volume/FPS, hang, corona cone, yellow markers); S0 tag-presence report; soak run for crash classes | Receipt-presence report naming tag/count/build mtime; every defect class marked VERIFIED or REOPENED with log evidence | rows 100-101 (`next-lanes.md:1293-1294`); MP1-MP14 (`morning-probe-checklist.md:55-76`) |
| **P1 — Static contract close-out** | G2, G3, G10, G11, G12: rows 102-111; 93-95; whiteout, sparkle residual, LSPD body; branding string scan vs de-brand report; per-gate `legacyFaithful` receipt; one `fxc /Fc` slot regeneration | All residual rows done; golden harness 0 fail; branding scan 0 hits | `next-lanes.md:1295-1304`; `dx9:322-326`; `native-menu-debrand.md:1-11` |
| **P2 — Compatibility layer** | G7, G8, G11: ASI interop matrix (Renewed, SilentPatch, CLEO, modloader); preset/migration round-trip per title; O3DE D3D9 field survey → S4 host-mount design; depth-source decision unblocking G6 | Matrix doc with file:line + test arm per ASI; S4 survey report; depth decision recorded | `dx9:305-313,336-339`; `MASTER-TODO.md:539`; row 79 |
| **P3 — Rendering upgrades** | G5, G6: SSR decision (adopt behind gate or record "not in DX9 budget"); forward+ widening only after P2 depth decision; sunShadow M2-M4; every upgrade through CE→Atom→RAGE + U0-U4 milestones | Caps log + tier matrix + no regression in `dx9:273-295` counts; per-upgrade receipt | `upgrade-ladder.md:382-394`; `dx9:209-227` |
| **P4 — UX/IA parity** | G9, G10, G2: author `docs/reports/gta6-menu-visual-research.md` + `docs/plans/gta6-look-menu-rearrangement-plan.md` from the ch 5 art contract (the two files named in the directive are absent); native menu polish sign-off; page/history/parity doc rewrites; commit authorisation (row 111) | Screenshot index signed (orchestrator/MiMo); look plan merged into ch 5 contract without erasing old evidence; commit hash recorded | `native-menu-perfection-plan.md:305-340`; `next-lanes.md:1300-1304` |

Ladder rule: no phase skips the one below (P0 evidence is a precondition for P2/P3 claims);
every row is **done-static** only until P0 reads its receipt (mantra `:286-287`).

---

## 5. Reusable lane prompt templates

All four embed **§1 verbatim** first. Add one line: `TASK: <lane>`.

**T5.1 Docs lane** ($0 free models; no code)
```text
ROLE: docs lane. WRITE SCOPE: <files> ONLY (new/rewrite); docs-only, no source edits, no build.
Read first: <grounding docs + code greps>. Re-verify every citation against the current tree
(file:line) — never copy line numbers from older reports. Cite or mark [UNVERIFIED].
Deliverable: <doc>, dense, headings+tables, 200-350 lines, Sources/evidence section.
Report: section list, anchors verified count, gaps flagged. End with:
Fix type: docs | Duration: <start-end from date -u> | Files: <path>
```

**T5.2 Fix lane** ($5 flash-fast single-file / $15 flash + planner; code)
```text
ROLE: fix lane. WRITE SCOPE: <files> ONLY. Single writer: <shared file> — hold the token, handoff
bundle = git diff --stat, file list, build exit, ASI bytes/mtime, receipt grep, rollback point.
Quiet window: do not start if another lane owns the file; never run premake5.lua.
Implement <bounded spec>; every new behaviour = Config key + default + `if (legacy_faithful())`
gate + throttled receipt tag (`dbglog_throttle`/`dbglog_first`).
Hardening/leak/refcount/fault-cleanup pass (ch 18, 12 points): no heap in hooks/draw; pre-seed
out-buffers before __try; SEH-fence untrusted calls; COM Release on every fault exit; restore
state via single writers (pipeL3Set, pipeUploadPBR, ZState_*); null/bounds guards; no new
non-POD globals; no per-frame unthrottled log.
Build: `python tools/fast_build.py --fastest` (shaders: --shaders, --check-shaders); report exit,
CSO counts, ASI bytes+mtime, key-string grep. Status = FIXED-UNVERIFIED until a run reads the tag.
Report: summary, changes by file, checks (commands/results/skips), gaps flagged.
Fix type: fix | Duration: <start-end> | Files: <paths>
```

**T5.3 Verification lane** (runtime; user/orchestrator/MiMo; the only lane that can flip
[UNVERIFIED] → VERIFIED)
```text
ROLE: verification lane — game runs are allowed and required; no source edits.
Preconditions: inventory build (ASI bytes+mtime), backup skygfx.ini, no config save while an arm
is active (`morning-probe-checklist.md:24`), one arm at a time, close game before INI edits.
Run: <MPn / row 100 script / soak>. Capture: skygfx_dbg.log grep list, screenshots, dump dir,
FPS sample, INI persistence after restart. Decision table: PASS / FAIL / INCONCLUSIVE with the
exact receipt line quoted. No receipt tag > 8 lines / 2 s.
Update ledgers: defect status in master-findings-map, board row in next-lanes (do not renumber),
MASTER-TODO fold-in. Report: verdict per arm, anchors, new gaps.
Fix type: verify | Duration: <start-end> | Files: <ledger docs>
```

**T5.4 Free-angel lane** ($0: beam/iceman/nemotron/glm-free/minimax/flint/particle/intellect via
`tools/angel_swarm.py`, 394 lines, `community-scaffold-2026-12-25.md:65-96`)
```text
ROLE: free-angel lane. Tiny, read-only or docs-only tasks only: S0 log reads, S1 contract audits,
receipt table re-verification, branding string scans. No code writes, no builds, no game runs.
Scope: <one surface / one report>. Output <= 150 lines, file:line every claim, [UNVERIFIED] where
no runtime proof. Rotate on 429/provider error; never hammer; lockout handled by angel_swarm.py.
Report: finding, anchors verified count, gaps flagged.
Fix type: docs | Duration: <start-end> | Files: <path>
```

---

## 6. Governance

| Resource tier | Route | Suitable work | Source |
|---|---|---|---|
| **$0** | Free angel swarm (iceman/beam/nemotron/flint/particle/intellect + glm-5.2 free, per `angel_swarm.py` tiers) | docs, S0/S1 analysis, branding scans, receipt audits | `community-scaffold-2026-12-25.md:25-30,70-73` |
| **$5** | `deepseek-v4.1-flash-fast` small fix lanes | single-file mechanical fixes, shader/tier patches | `:28`; mantra `:253` |
| **$15** | `deepseek-v4.1-flash` + one planner | cross-file fixes, subsystem adapters | `:29`; mantra `:254` |
| **$50+** | `deepseek-v4-pro` / `mimo-v2.6-pro` wave fan-out | host mounts, gated upgrades, large programs | `:30`; mantra `:255` |

Self-healing: rotate on 429/provider error, fallback chains, docs-only lanes when code routes are
empty, complex code queues when paid routes are empty (`community-scaffold-2026-12-25.md:31-35`).

| Trinity role | Who | Owns | Contract |
|---|---|---|---|
| Lead programmers | DeepSeek v4.1 models | Code lanes: builds, shaders, state contracts, receipts, connector | ship against `file:line`; single-writer holds |
| Senior art director | MiMo 3.6 Pro (MiMo-V2.6-Pro) | Art judgment, screenshots sign-off, GTA VI look study (P4-1) | judges with evidence; no code around the gate |
| Scaffolding / HR | GLM | Structure, planning, role assignment, lane hygiene | no scope creep |
| Guide | Orchestrator | Context, collation, dispatch, patching between; authorises commits | one scope per lane |

→ `remaster-movement-mantra.md:231-262,122-127` of `master-findings-map.md`.

**Continuity (mantra §9, `:316-329`):** every role has a relief-clone bench; a clone keeps the seat
warm and steps back — "no one replaces no one"; same rules bind the bench; all water is water A12.

**No-hubris (Entrada lessons, mantra `:326`; `entrada-interactive-2015-lessons.md`):** IP/contract
provenance is production-critical; never ship an expectation gap as a promise; show visible cadence
in small gated rungs; critique is signal; the open bridge outlives any steward. Confidence labels
carried, not upgraded.

**Hardware-gated upgrades:** `admit = hardware_supports(feature) && spec_matches(contract)`
(`dx9:158-173`, mantra A3/A5); caps probe is the only truth (`pipeline_shaders.cpp:293,298-303`
logs `MaxPixelShader30InstructionSlots` once); tiers are the landing place before a hardware gate
(`quality.hlsli` `SKYGFX_QUALITY`/`SFX_*`, `dx9:200-207`); depth-dependent upgrades stay BLOCKED,
not faked (`MASTER-TODO.md:178-180`).

**Single-writer / quiet-window:** never raw L3 state outside `pipeL3Set`; never manual c2/c22/c23
upload; never Release `g_iblTex`/`g_ssaoDepthTex` from a consumer (`dx9:108-152,225-228`; mantra
`:263-274`); serialized files (`menu_native.cpp`, `menu_internal.h`, `menu_native_bridge.cpp`,
`menu_native.h`, `build/skygfx.vcxproj`) take one writer token at a time (`native-menu-perfection-plan.md:3096-3101`);
default build `python tools/fast_build.py --fastest` (AGENTS.md Build).

---

## 7. Sources / evidence (anchors re-verified in this lane, 2026-12-25 ~17:30Z)

| # | Anchor | Claim |
|---|---|---|
| 1 | `docs/plans/remaster-movement-mantra.md:26-53` | Mantra + short form (bridge, gate, native menu, all water is water) |
| 2 | `docs/plans/remaster-movement-mantra.md:61-75` | Axioms A0-A12 (A3 hardware+spec, A7 native home, A12 water) |
| 3 | `docs/plans/remaster-movement-mantra.md:231-262` | Trinity roles + price tiers |
| 4 | `docs/plans/remaster-movement-mantra.md:263-274` | Single-writer discipline |
| 5 | `docs/plans/remaster-movement-mantra.md:316-329` | Continuity §9 + Entrada anti-hubris |
| 6 | `docs/plans/community-scaffold-2026-12-25.md:5-21` | LEGO connector + hardware/spec gate + O3DE bridge files |
| 7 | `docs/plans/community-scaffold-2026-12-25.md:25-35,65-96` | Tiers, self-healing, `angel_swarm.py` (394 lines, stdlib only) |
| 8 | `docs/reports/dx9-connector-scaffold.md:45-60` | 9 connector surfaces + owners |
| 9 | `docs/reports/dx9-connector-scaffold.md:71-85` | Post-split swap units + line counts |
| 10 | `docs/reports/dx9-connector-scaffold.md:158-173` | Gate predicate; `GetDeviceCaps` truth |
| 11 | `docs/reports/dx9-connector-scaffold.md:175-198` | SM3.0 caps / 7 over-512 shaders / depth deferred |
| 12 | `docs/reports/dx9-connector-scaffold.md:200-207` | Quality tiers as data (`quality.hlsli`, water 4×4) |
| 13 | `docs/reports/dx9-connector-scaffold.md:273-295` | Counts inventory (11 surfaces, 81 rows, 96/0 CSO, 113/0) |
| 14 | `docs/reports/dx9-connector-scaffold.md:305-313` | Integration stages S0-S5 |
| 15 | `docs/reports/dx9-connector-scaffold.md:322-363` | Open questions (slot list, no runtime receipt, O3DE survey, depth) |
| 16 | `docs/plans/upgrade-ladder.md:15-44,382-394` | CE→Atom→RAGE doctrine; milestones U0-U4 |
| 17 | `docs/reports/legacy-faithful-plan.md:32-66` | 81 non-EXACT rows, 76 gated, master switch default 0 |
| 18 | `docs/reports/master-findings-map.md:15-33` | Defect classes A-O + statuses |
| 19 | `docs/reports/master-findings-map.md:107-113,122-127` | Still-open list; role map |
| 20 | `docs/plans/native-menu-perfection-plan.md:142-177` | Ch 1 mission/scope/acceptance |
| 21 | `docs/plans/native-menu-perfection-plan.md:305-340` | Ch 5 vanilla SA art contract constants |
| 22 | `docs/plans/native-menu-perfection-plan.md:1010-1057` | Ch 18 12-point hardening checklist |
| 23 | `docs/plans/native-menu-perfection-plan.md:3077-3110` | Ch 71 phases + single-writer lock |
| 24 | `docs/plans/native-menu-perfection-plan.md:3612-3636` | Ch 91 A20 verification/final report steps |
| 25 | `docs/plans/next-lanes.md:3-27` | State 17:02Z: 29 sections/57 pages/361 rows, ASI 3,045,888 B, rows 100-101 unrun, totals 111/46/65 |
| 26 | `docs/plans/next-lanes.md:180-183` | FPS 30-96 typical, heavy 6-18 |
| 27 | `docs/plans/next-lanes.md:1283-1304` | Rows 100-111 full text |
| 28 | `docs/MASTER-TODO.md:7-46` | Refresh, hardening count 26, board totals |
| 29 | `docs/MASTER-TODO.md:138-139` | sunShadow M1 wired; bias columns SC 30/31/32 |
| 30 | `docs/MASTER-TODO.md:167-171` | Open crashes 0x7F9A3C/0x465F3F; 47 dumps; Renewed split |
| 31 | `docs/MASTER-TODO.md:178-180` | Depth-dependent features deferred indefinitely |
| 32 | `docs/MASTER-TODO.md:539` | SilentPatch double-hook note (~60 unverified sites) |
| 33 | `docs/reports/morning-probe-checklist.md:24,55-76` | Safety rule (no save during A/B); MP1-MP14 schedule |
| 34 | `src/skygfx.h:224-232` | `Pipeline` enum: PBR, PS2, XBOX, MOBILE, GTAIV, GTA5 |
| 35 | `src/skygfx.h:288,322-323` | `NUM_PRESETS` + `presetConfigs`/`presetNames` externs |
| 36 | `src/skygfx.h:305-312,429-447,453-457,497` | grade/ssao/smaa/motionBlur/ivGrade fields |
| 37 | `src/skygfx.h:422-493,568-580,652-671,925-946` | SSS, lens CA/vignette, radiosity, heightFog/godRays, DOF/bloom/tonemap/grain |
| 38 | `src/skygfx.h:862,903-913,976,1029-1045` | `shadowContractEnable`, `treeAlphaMipBoost`, `bldSplatTerrainOnly`, `bldTacOpaqueAlphaGuard`, `ededWindEnable`, `shadowMode`, `sunShadowEnable`, `legacyFaithful`, `shadowBiasModel` |
| 39 | `src/core/presets_table.cpp:4-23` | 17 preset names incl. `Vanilla`, `Vanilla+QoL`, `skygfxplusultramaxdeluxe` |
| 40 | `src/core/presets.cpp:90` | `[Preset] applied=` receipt |
| 41 | `src/core/main_config.cpp:903,940-960,2880` | `applyLegacyFaithfulOverrides` + zeroed levers |
| 42 | `src/render/pipeline_shaders.cpp:293,298-303` | `GetDeviceCaps` + one-shot `MaxPixelShader30InstructionSlots` log |
| 43 | `ls src/render/postfx*.cpp` | 36 postfx TUs on disk |
| 44 | `docs/reports/native-menu-debrand.md:1-11` | De-brand pass (drawn strings only) |
| 45 | find/grep (this lane) | `gta6-menu-visual-research.md`, `gta6-look-menu-rearrangement-plan.md` absent; 0 GTA VI mentions in `docs/`; 0 SSR keys in `src/skygfx.h` |

*Charter only; the single write is this file. No build, no game run, no INI touch.*
