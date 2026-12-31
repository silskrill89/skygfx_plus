# GTA V Mode Program

Program owner: lane dispatcher. Status: PLANNING (no code landed yet).
Target: a dedicated GTA V / RAGE-style rendering mode (`PIPELINE_GTAV`) built from
Rockstar logic, not from screenshots or guesswork.

## Doctrine (applies to every lane)

1. **VERIFIED vs UNVERIFIED.** Every ported behaviour is tagged:
   - `VERIFIED` = traced to real Rockstar source, with `path:line` evidence
     recorded in the port notes and in the parity matrix.
   - `UNVERIFIED` = derived from docs, videos, reimplementation, or inference.
   `UNVERIFIED` ports ship **off by default** and never claim parity.
2. **Legacy paths keep working.** With GTA V mode off, every existing preset
   (`PBR`, `PS2`, `Xbox`, `Mobile`, `GTAIV`) must behave exactly as today.
   Existing enums are extended, never reordered: `src/skygfx.h:224-233`.
3. **Every new effect is toggleable.** Each effect gets an INI key, a default,
   and an ImGui row (see `docs/INI Configuration.md` pipeline section). No
   always-on effects.
4. **SM3.0 / D3D9 only.** GTA V shaders are DX11/SM5. Every port must be
   downgrade-annotated per `docs/SM3.0 D3D9 Limits and Restrictions.md` and
   `docs/plans/dx9-sm30-limits.md` (drop tessellation, MRT packing, compute;
   keep what maps to ps_3_0/vs_3_0).
5. **One writer per file per wave.** `postfx.cpp`, `vehiclePipe.cpp`,
   `buildingPipe.cpp`, `waterPipe.cpp`, `pipelinecommon.cpp`, `main.cpp` are
   serialized lanes, same rule as `docs/plans/feature-backport-program.md:31`.

## Program goal

A `pipeline=GTAV` preset that reproduces GTA V's rendering *decisions*
(lighting model, vehicle shading, water, shadows, tonemapping) inside the
SM3.0 envelope, with each piece independently toggleable, each piece
labelled by evidence level, and zero regressions to the other presets.

Non-goals: RAGE asset formats, physics, streaming, post-2013 DLC shaders,
anything requiring SM4/5.

## Existing baseline (reuse, don't redo)

- `PIPELINE_GTAIV` preset and IV postfx: `src/skygfx.h:230`,
  `docs/GTA IV Mode.md` (Hable tonemap, vignette, saturation semantics).
- GTA V-style weather/timecycle expansion: `docs/Weather Timecycle.md`,
  `src/Core/weather.cpp` (282 LOC, per `docs/File Inventory.md:20`).
- PBR core (GGX/Smith/Schlick/cloud shadow): `docs/PBR Common.md`,
  `shaders/include/PBR_Common.hlsl`.
- BRDF references incl. the Courreges GTA V study: `docs/BRDF Reference.md`.
- Water recon already done from real RAGE source: `docs/plans/water-refs.md`
  (`rage\GTAV Source\...\shader_source\Water\`, water-refs.md:134-146).
- Deep audits: `docs/reports/deep-audit-render-core.md`,
  `deep-audit-world-pipes.md`, `deep-audit-extras-rw.md`,
  `deep-audit-master-plan.md`.

## Workstreams

| ID | Workstream | Owner lane type | Depends on | Default state |
|----|------------|-----------------|------------|---------------|
| GV1 | Source inventory | explorer (read-only) | — | gate for all |
| GV2 | Parity matrix | explorer + doc-writer | GV1 | living doc |
| GV3 | Vehicle shading | explorer → fixer | GV1, GV2 | off |
| GV4 | Lighting model | explorer → fixer | GV1, GV2 | off |
| GV5 | Water | explorer → fixer | GV1, GV2 | off |
| GV6 | Shadows | explorer → fixer | GV1, GV4 | off |
| GV7 | Tonemap | explorer → fixer | GV1, GV2 | off |
| GV8 | Rockstar logic fixes | oracle → fixer | GV1 (findings) | n/a (correctness) |
| GV9 | Mode plumbing | fixer | GV3/GV4/GV5/GV6/GV7 first toggles | preset hidden until 1 effect VERIFIED |

Dependency graph: `GV1 → GV2 → {GV3, GV4, GV5, GV7}`, `GV4 → GV6`,
`GV1 → GV8`, `{GV3..GV7} → GV9` (GV9 scaffolding may start early behind a
compile-time-off toggle, but the preset is not exposed until a VERIFIED effect
exists).

---

## GV1 — Source inventory

**Inputs**
- Rockstar source roots already used by this repo:
  `E:\dev(dave)\releases\GTASource\rage\GTAV Source` (water-refs.md:25,61),
  `rage\GTAV Source\src\dev_ng\game\shader_source\` (water-refs.md:134).
- Local recon copies: `C:\Users\aaaaaaaaa\Downloads\P1\gta5\...` (water-refs.md:22-24).
- `docs/plans/water-refs.md` as the template for how a verified inventory looks.

**Outputs**
- `docs/reports/rage-source-inventory.md`: every relevant source file with
  path, LOC, subsystem tag, and what it renders. Minimum subsystem tags:
  vehicle, lighting/timecycle, weather, water, shadows, postfx/tonemap,
  materials, world.
- Per-file hash so later ports can prove which revision they were verified against.

**Acceptance criteria**
- Every shader `.fx/.fxh` under `shader_source` that belongs to the nine
  workstreams is listed, none silently skipped.
- Each entry has a revision hash and a VERIFIED/UNVERIFIED tag.
- No code changes in this workstream.

---

## GV2 — Parity matrix

**Inputs**
- GV1 inventory.
- Current implementation surface: `src/skygfx.h` enums,
  `docs/Implemented Features.md`, `docs/vehicle-parity-deltas.md`,
  `docs/plans/vehicle-parity-deltas.md`.

**Outputs**
- `docs/reports/rage-parity-matrix.md` (**currently pending** — does not exist):
  one row per GTA V feature: `feature | RAGE source ref | our status
  (MISSING/PARTIAL/PRESENT) | evidence level | toggle key | lane`.
- Status legend fixed in the doc header; rows only change with `file:line` evidence.

**Acceptance criteria**
- Every feature named by GV3-GV8 has a row before its lane starts.
- No row claims VERIFIED without a source citation.
- Matrix regenerated at the end of each wave; stale rows are marked, not deleted.

---

## GV3 — Vehicle shading

**Inputs**
- RAGE vehicle shaders (`vehicle_*.sps/.fxh`, `vehicle_common`, paint/envmap
  paths) from GV1.
- Our vehicle stack: `src/render/vehiclePipe.cpp`, `shaders/ps/VehiclePBR_Modern.hlsl`,
  `docs/VehiclePBR Modern.md`, `docs/Vehicle Pipeline.md`,
  `docs/plans/vehicle-parity-deltas.md`.
- Register contract: c22/c23 via `pipeUploadPBR()` only (AGENTS.md rule).

**Outputs**
- GTA V vehicle shader variants (new HLSL entries, compiled as `ps_3_0/vs_3_0`).
- Side-by-side spec notes: RAGE material model vs our PBR (paint, clearcoat,
  glass, dirt, envmap, livery/mask channels).
- INI toggles: `gtavVehicleShading`, per-feature sub-toggles (paint, glass,
  envmap, dirt).

**Dependencies**: GV1 (source), GV2 (rows).
**Acceptance criteria**
- Each ported feature is a toggleable variant; with `gtavVehicleShading=0`
  the PBR vehicle path is byte-for-byte the current behaviour.
- No manual c22/c23 uploads; CSO/source hashes recorded.
- Green build via `python tools/fast_build.py`, log clean of new errors.
- Parity claims only for VERIFIED items; others labelled in the matrix.

---

## GV4 — Lighting model

**Inputs**
- RAGE lighting shaders: direct/ambient split, timecycle-driven colours,
  specular model, hemisphere/ambient probes (`shader_source` lighting set).
- Our lighting: `src/render/pipelinecommon.cpp` (light uploads),
  `docs/Unified Pipeline.md`, `docs/Weather Timecycle.md`,
  `src/Core/weather.cpp`.

**Outputs**
- A GTA V lighting parameter set (ambient/direct ratios, colour temperature,
  exposure hooks) driven by the existing timecycle expansion.
- Documented register mapping for the new PS/VS constants.
- INI toggles: `gtavLighting`, `gtavLightingScale`, and per-term toggles.

**Dependencies**: GV1, GV2. GV6 consumes this.
**Acceptance criteria**
- Day/night cycle stays continuous (no pops) across all weather rows.
- `gtavLighting=0` restores current ambient/direct behaviour exactly.
- Every constant has a source citation or is explicitly UNVERIFIED.

---

## GV5 — Water

**Inputs**
- Already-verified RAGE water source recon: `docs/plans/water-refs.md:134-146`
  (`water.fx`, `water_common.fxh`, `waterTex.fx`, foam/river variants,
  `Water.cpp`).
- Our implementation: `src/render/waterPipe.cpp`, `docs/Water Rendering.md`,
  `docs/artifacts/intro-water-analysis.md`.
- Recent SA-side facts: `water.dat` has no per-corner alpha; SA alpha is per
  layer (`docs/plans/water-refs.md:154-159`).

**Outputs**
- GTA V water variants: ocean bump, foam, fresnel, depth blend, pierce,
  sun glitter, specular falloff.
- A constants table: RAGE value vs our value vs evidence level.

**Dependencies**: GV1, GV2.
**Acceptance criteria**
- SM3.0 downgrade notes per feature (no VTF >64×64, no MRT packing).
- Toggle off restores current water path.
- Constants that matched P1/gta5 copies are marked VERIFIED with both refs;
  the river pierce discrepancy (`1/1.65`, `+SunDirection`) is resolved or
  explicitly left UNVERIFIED (water-refs.md:142-143).

---

## GV6 — Shadows

**Inputs**
- RAGE shadow shaders (cascade setup, PCF kernel, cloud shadow, bias).
- Our shadow state: `postfx.cpp` shadow passes, `docs/PostFX Pipeline.md`,
  `docs/artifacts/shadow-brightness-defects.md`, `docs/artifacts/intro-shadows-analysis.md`.
- GV4 lighting output (shadow terms must match the adopted lighting model).

**Outputs**
- GTA V shadow sampling/bias variant, cascade blend notes, and toggles
  (`gtavShadows`, kernel-size knob).
- Defect list mapping our known shadow artifacts to RAGE behaviour.

**Dependencies**: GV1, GV2, GV4.
**Acceptance criteria**
- No new peter-panning/acne regressions vs current shadows with mode off.
- Render state fully saved/restored (AGENTS.md render-state rule).
- Toggle off = current shadow path; toggle on is opt-in.
- Kernel cost measured; document the fps delta.

---

## GV7 — Tonemap

**Inputs**
- RAGE postfx/tonemap source (`postfx_*`, tonemap curves, colour grading).
- Our tonemap stack: `docs/PostFX Pipeline.md`, `docs/Color Grading.md`,
  `docs/GTA IV Mode.md` (Hable curve already implemented), `postfx.cpp`.

**Outputs**
- GTA V tonemap operator (curve + grading + vignette/desat semantics),
  implemented as a new `ColourFilter` variant or an internal postfx mode.
- Parameter table with RAGE defaults vs our defaults.

**Dependencies**: GV1, GV2.
**Acceptance criteria**
- UI stays visible (unbind rule from GTA IV mode, `docs/GTA IV Mode.md:45`).
- Toggle off restores current colour filter exactly for every preset.
- No double-tonemap when combined with IV mode (mutually exclusive or
  documented ordering).

---

## GV8 — Rockstar logic fixes

**Inputs**
- GV1 findings where our behaviour differs from RAGE *logic* (not just look):
  matrix conventions, winding/culling, alpha test, light attenuation,
  timecycle blending, normal-map handedness.
- Existing defect docs: `docs/FIXLOG_PBR_NullFrame_Deref.md`,
  `docs/artifacts/light-defects.md`, `docs/artifacts/alpha-defects.md`,
  `docs/reports/deep-audit-render-core.md`.

**Outputs**
- One fix per finding: `file:line` before/after, RAGE citation, why our
  previous behaviour was wrong, and whether it changes legacy output.
- Verdict per fix: `GLOBAL` (correctness, applies to all presets) or
  `GTAV-ONLY` (behind the mode toggle).

**Dependencies**: GV1. Runs in parallel with shading workstreams.
**Acceptance criteria**
- Every `GLOBAL` fix ships with a before/after screenshot or numeric probe and
  does not regress PS2/Xbox/Mobile/GTAIV presets.
- Every fix has a VERIFIED or UNVERIFIED tag; UNVERIFIED fixes are opt-in.
- No drive-by refactors: fix scope only.

---

## GV9 — Mode plumbing

**Inputs**
- `src/skygfx.h:224-233` (Pipeline enum), `src/core/main.cpp` INI parsing and
  pipeline switch, `docs/INI Configuration.md:12-24`, ImGui menu code.
- First VERIFIED effect from GV3-GV7.

**Outputs**
- `PIPELINE_GTAV` appended after `PIPELINE_GTAIV` (never reorder).
- Mapping entry: building pipe, vehicle pipe, colour filter, and postfx mode.
- INI keys + defaults (all new effects default off), ImGui rows, and a
  documented preset description.
- `docs/INI Configuration.md` and `docs/Unified Pipeline.md` updated.

**Dependencies**: at least one VERIFIED effect from GV3-GV7.
**Acceptance criteria**
- `pipeline=GTAV` loads, runs, and exits cleanly; preset hidden or marked
  experimental until then.
- Legacy presets unchanged with GTAV off (full regression sweep, GV2 matrix).
- Every effect has a toggle; no key exists without a reader and a menu row.
- Build green and deployed via `python tools/fast_build.py`; launch smoke test
  in `E:\games\gtasa_skygfx_plus` with a clean `skygfx_dbg.log`.

## Cross-reference index

| Doc | State |
|-----|-------|
| `docs/reports/rage-parity-matrix.md` | **PENDING** (GV2 output) |
| `docs/reports/rage-source-inventory.md` | **PENDING** (GV1 output) |
| `docs/plans/water-refs.md` | EXISTS — verified RAGE water recon |
| `docs/GTA IV Mode.md` | EXISTS — tonemap/postfx precedent |
| `docs/INI Configuration.md` | EXISTS — pipeline key table |
| `docs/SM3.0 D3D9 Limits and Restrictions.md` | EXISTS — downgrade constraints |
| `docs/plans/dx9-sm30-limits.md` | EXISTS — SM3.0 feature budget |
| `docs/BRDF Reference.md` | EXISTS — BRDF + GTA V study notes |
| `docs/PBR Common.md` | EXISTS — shared PBR core |
| `docs/Weather Timecycle.md` | EXISTS — GTA V-style timecycle expansion |
| `docs/Water Rendering.md` | EXISTS — current water path |
| `docs/PostFX Pipeline.md` | EXISTS — shadow/tonemap passes |
| `docs/plans/feature-backport-program.md` | EXISTS — lane/wave format precedent |
| `docs/reports/deep-audit-*.md` | EXISTS — baseline audits |

## Lane dispatch rules

- GV1 and GV2 are read-only recon lanes; no code edits.
- GV3-GV7 follow `explorer` recon → `fixer` implementation, one writer per file.
- GV8 may run `oracle` for convention decisions before `fixer` touches code.
- Every lane report ends with: commands run, exit status, `file:line`
  evidence, VERIFIED/UNVERIFIED verdict per finding, and a KEEP/FIX/REVERT
  recommendation (same contract as `docs/plans/30-lane-fix-program.md:62-68`).
- A lane that cannot cite real source must say so and mark its output UNVERIFIED.
