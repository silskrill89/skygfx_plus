# Spec ↔ docs correlation (LA-1992) — two halves

Date: 2026-12-31 · Lane A (render/shader, below) + lane B (core/race/extras/world, §at end).
Read-only on code; writes only `docs/**`. Method: structure-first — for each render subsystem
(`src/render/` 165 files, `shaders/` 98 `.hlsl` + 10 `.hlsli`) list files, grep every `docs/**.md`
for each stem (165 + 108 stems scanned; **0 files have zero doc mentions** — the gaps are at
*meaning* level), then spot-check claims against actual `file:line`. Cross-referenced
(`source-coverage-map.md`, `spec-match-audit.md`, `receipt-catalog.md`, `hook-inventory.md`,
`docs/ini_map.md`, `deep-audit-shaders.md`, `dead-shader-resources.md`) instead of re-inventing
their inventories — §3 below records where they disagree with each other or with the tree.

## Core/race half: see lane B (§`Core/race/extras/world half` at the end of this file)

---

## Render/shader half (lane A)

### R1. Stray features (code exists; no meaning-level doc)

| # | Feature | Where | One-line purpose | Status |
|---|---|---|---|---|
| RS1 | **New render TUs `atmos_system.h`, `vehicle_system.cpp/.h`** | `src/render/` (untracked, new) | atmosphere unification + vehicle-system split | 0 mentions in `source-coverage-map.md` §1, `docs/INDEX.md`, `AGENTS.md`; documented only by their own new reports (`atmosphere-unification.md`, `vehicle-unification.md` — themselves untracked and not in the INDEX router) |
| RS2 | **`waterStyle=3` GTA5 water entry** (`Water_Parallax.hlsl [main_gta5]` → `Water_GTA5.cso`, `IDR_WATER_GTA5`) | `shaders/ps/Water_Parallax.hlsl:9`, `tools/fast_build.py` multi_entry | dedicated RAGE-style water style | **absent from `docs/Water Rendering.md`** (0 hits for `waterStyle`/`GTA5`); lives only in code comments + INI key rows |
| RS3 | **Glass PS registers beyond c22/c23** — `Glass_Vehicle.hlsl:29-37` also reads `c1` tanFov, `c12` sun dir, `c25-c28` view basis/sky, `c46` layerCfg | `shaders/ps/Glass_Vehicle.hlsl` | glass shading inputs | `docs/Glass Shader.md` documents only c22/c23 (addendum added) |
| RS4 | **`edgeParams` c112** (building edge-smooth strength, read by `main_building`) | `VehiclePBR_Modern.hlsl:80`, uploaded `buildingPipe.cpp:3723-3726,3986-3989` | per-mesh edge smoothing | meaning exists only in `q29-shader-bounds-proof.md:65-66` + `upgrade-ladder.md` CE-27; no root building doc mentions it |
| RS5 | **8 stray `.cso` committed inside `shaders/`** + stale `shaders/shaders.bat` (would overwrite multi-entry CSOs) and `ps/compile_smaa.bat` (hardcoded dead path) | `shaders/ps/*.cso`, `shaders/vs/*.cso` | prebuilt/frozen binaries in the source tree | documented **only** in dated `deep-audit-shaders.md` §6G; the current `dead-shader-resources.md` covers `resources/cso/` only, not these |
| RS6 | Receipt-level: **35 UNKNOWN receipt tags** | `receipt-catalog.md` coverage line | per-frame diagnostics with no known meaning | register exists (`receipt-catalog.md`); not re-listed here — no meaning doc anywhere |

(File-level scan: every `src/render/*.{cpp,h}` and `shaders/**` stem has ≥2 doc hits once
inventories are excluded; the "stray" problem is meaning-level, and the four inventories
(source-coverage/hook/receipt/ini) already register most of it.)

### R2. Dead docs (stale claims vs current code)

| # | Doc | Stale claim | Reality (evidence) | Disposition |
|---|---|---|---|---|
| D-R1 | `docs/Shader Architecture.md` | directory tree lists **ghost files** (`GTAIV_ps20.hlsl`, `SSAO_ps20.hlsl`, `SSAO_ps20_simple.hlsl`, `SSAO_ps20_depthonly.hlsl`, `PBR_Lighting.hlsl` — none exist); "ps/ (35 files)" (actual 68); "thin wrappers `#include` the merged source" (no wrapper exists — `ps/simplePS.hlsl` is standalone, 0 includes); "`buildingPipePS` 5 entries / `stochasticBuildingPS` 3 / `vehiclePipeVS` 10" (actual 6 / dead / **9**); "`unifiedPipe` = live 4-pass chain" (dead source); "Building shaders `ps_2_0`/`vs_2_0`" (everything is `ps_3_0`/`vs_3_0`, `fast_build.py` single-entry loop); "`fix_build.py` compiles each wrapper" | tree is a pre-consolidation snapshot | **banner added** pointing to `shaders/` source + `fast_build.py` multi_entry + `deep-audit-shaders.md` as truth |
| D-R2 | `docs/Building Pipeline.md` | PBR row "VS Used: `xboxBuildingVS`/`xboxBuildingWindVS`" and Render-Flow "PBR path → xboxBuildingVS" | PBR binds **`buildingPBRVS`** (`pipeline_shaders.cpp:551`, `buildingPipe.cpp:4325`); the Xbox pair is only the fallback when `buildingPBRVS == NULL` (`buildingPipe.cpp:4318` `fallbackSelected`, binds `:4326/:4328`) | **row + flow fixed** + banner |
| D-R3 | `docs/Building Pipeline.md` | "`buildingPipePS.hlsl` — 5 entry points"; `stochasticBuildingPS.hlsl` presented as a live build input | root file has **6** entries (adds `main_terrainSplat`); only `main_terrainSplat` is compiled from the root (`fast_build.py` multi_entry), the other 5 compile from the `ps/` copies; `stochasticBuildingPS.hlsl` has no build rule, never embedded (`dead-shader-resources.md` §C) | **fixed** (count row + table row + banner) |
| D-R4 | `docs/Vehicle Pipeline.md` §Shader Consolidation | "`main_envCar`" entry in VehiclePBR Modern; "Individual wrapper files (`envCarPS.hlsl`, etc.) redirect to the merged source" | **`main_envCar` does not exist** anywhere (grep 0 hits in `VehiclePBR_Modern.hlsl`); `envCarPS.hlsl` is standalone (0 `#include`), separate `IDR_ENVCARPS` CSO | **banner added** |
| D-R5 | `docs/Vehicle Pipeline.md` rows | `mobileVehiclePipeVS` / `mobileVehiclePipePS` | no such files; CSOs are `mobileVehicleVS.cso` / `mobileVehiclePS.cso` built from `vehiclePipeVS.hlsl [main_mobileVehicle]` / `VehiclePBR_Modern.hlsl [main_mobileVehicle]` | covered in banner |
| D-R6 | `docs/VehiclePBR Modern.md` | register table rows c0/c2/c4; "Profile … ps_2_0 (legacy entry points)"; features "Cloud shadow FBM noise", "Normal buffer blending (stereo disparity)"; `c22.w = envFresnel`; `metallicFactor = saturate((specF0-0.5)*2)` | c0/c2/c4 **deleted from the shader** (`VehiclePBR_Modern.hlsl:104-107` "Whole registers with no reader at all were deleted … c0 surfProps, c2 eyePos, c4 cloudShadow, c29 screenSize, s4 normalBufTex"); all 7 entries compile `ps_3_0` (`fast_build.py` multi_entry); `s4` unread by every entry (`:44-46`); `c22.w` = **metallicness** (`:61`, `:501-521`, `pipelinecommon.cpp:55`) | **banner + the 3 table rows + profile line fixed** |
| D-R7 | `docs/reports/deep-audit-shaders.md` (2026-12-20) | §5 "TonemapLUT has no source/CSO in this tree"; §6C `main_gta5` never built; §6D `buildingPipePS` never compiled + `terrainSplatPS` never assigned; §6 counts 91 sources/100 CSOs/90 RCDATA/10 unembedded; cites into `pipelinecommon.cpp:858-874`/`:1148-1170` | TonemapLUT exists (417 lines, `IDR_TONEMAPLUT 269`, `shader_variants.cpp:151`, loaded `postfx_newfx.cpp:104`); `main_gta5` is in multi_entry → `Water_GTA5.cso`; `terrainSplatPS` embedded + consumed (`bld_variants.cpp:272 buildingPipe_terrainSplatPS`); counts now **108 sources / 117 CSOs / 104 RCDATA / 13 unembedded**; slot table moved to `pipeline_shaders.cpp:295-303`, `pipeUploadPBR` to `pipelinecommon.cpp:60-66` | **superseded-claims banner added** |
| D-R8 | `docs/reports/source-coverage-map.md` §5/§1/§2 | "ps/ 70 … root 3" (sums to 99 ≠ its own 98); `buildingPipePS.hlsl` row claims 6 entries built from the root; `vehiclePipe.cpp (5338)`, `main_config.cpp (4115)`, `skygfx.h (1855)`, "42 `postfx_*.cpp` + `postfx.cpp`"; hook row `vehiclePipe.cpp:5315` | actual `ps/` 68, root 4 (68+19+4+7 = 98); root builds only `main_terrainSplat`; LOC 5401 / 4172 / 1884; **36** `postfx*.cpp` repo-wide; `InjectHook(0x5D9FE9…)` is at `vehiclePipe.cpp:5378` (matches `hook-inventory.md`) | **errata addendum appended** to lane B's errata block |
| D-R9 | `docs/Forward Plus Rendering.md` | 11 line cites into `forwardplus.cpp:10-15/:398-452/:438-452` + `VehiclePBR_Modern.hlsl:279/:927-930` | constants moved to `fp_internal.h:9-14` (`FP_TILE_SIZE`/`FP_GRID_W/H`/`FP_MAX_LIGHTS`/`FP_LIGHTS_PER_TILE`/`FP_MAX_LIGHTS_GPU`); culling is `fp_cull.cpp:13` (called `forwardplus.cpp:413`); two-nearest resolver is `VehiclePBR_Modern.hlsl:320 ClusterResolve2`; Burley def `:415-422` | **all cites fixed** + refresh note |
| D-R10 | `docs/File Inventory.md` banner | "**107 hook addresses** (see hook-inventory.md)" and "**325 unique INI keys** (see ini_map.md)" | hook-inventory enumerates **≈214** unique addresses (§0) and calls 107 approximate; `ini_map.md` says **363 keys** — the banner misquotes its own pointer docs | **fixed** |
| D-R11 | `AGENTS.md` (lane-owned, **cannot edit** — reported for owner) | §PBR Shader Register Layout PS: `c0 surfProps`, `c2 eyePos`, `c4 cloudShadow`; VS list "c24-c27 world / c29 shader params / c30-c31 day-night / c32-c35 texmat / c36 eye" presented as "buildingPBRVS **/** vehiclePBRVS"; §Key Source Files "shader loading (`CreateShaders`)` in `pipelinecommon.cpp`"; subsystem map "postfx*.cpp (43 TUs)" | see register table (§Shader tree) — c0/c2/c4 deleted; the VS list is **buildingPBRVS-only** (`vehiclePipeVS` uses `world c30-c33`, `eyePos c34`, declares no c29, has no day/night/texmat); shader loading now `pipeline_shaders.cpp:551`; actual **36** postfx TUs | flagged for AGENTS owner |
| D-R12 | `docs/reports/aces20-official-alignment.md` | latch `postfx_colourfilter_modern.cpp:627-657` (3 cites), slew `:558-590`, ease `:1081-1147` | current tree: latch unit **`:650-680`** (`s_eyeDark` at :670), slew starts `:578`, ease constants start `:1093` (`kEyeDtMax` :1097) | **deliberately NOT edited**: that cpp is `git M` (unbuilt-batch lane) and aces20 was updated by a concurrent lane today — cites would be stale on arrival; re-grep after that batch lands |

### R3. Contradictions (doc ↔ doc, doc ↔ code) — render/shader

| # | Claim A | Claim B | Truth in tree |
|---|---|---|---|
| C-R1 | `source-coverage-map.md` §5: `buildingPipePS.hlsl` compiles 6 entries (root) | `fast_build.py` multi_entry has exactly **one** row for it (`main_terrainSplat`); the other five compile from `ps/simplePS` etc. | B — source-coverage row conflates root file with its `ps/` twins |
| C-R2 | `source-coverage-map.md` §5 "88 entry files (ps/ 70, vs/ 19, root 3) + 7 include = 98" | 70+19+3+7 = **99** (self-contradiction); actual ps/ 68, root 4 | actual tree: 68+19+4+7 = 98 |
| C-R3 | `deep-audit-shaders.md` §6: 91 sources / 100 CSOs / 90 RCDATA / **10** unembedded | `dead-shader-resources.md` (12-31): **13** unembedded; tree: 108 sources / 117 CSOs / 104 RCDATA (re-verified one-by-one this lane) | current tree — DA7 counts are an 12-20 snapshot |
| C-R4 | `deep-audit-shaders.md` §5/§C/§D: TonemapLUT absent, terrainSplat unreachable, `main_gta5` unbuilt, 3 root files never compiled | tree (above, D-R7) | tree — DA7's three "dead" claims are all live now |
| C-R5 | `AGENTS.md` + `docs/VehiclePBR Modern.md` register maps | `shaders/ps/VehiclePBR_Modern.hlsl:54-111` declarations + deletion note | shader (see register table) — **P0** |
| C-R6 | `docs/Shader Architecture.md` "thin wrappers / entry counts / ps_2_0" | tree + `fast_build.py` | tree |
| C-R7 | `source-coverage-map.md` §2 `0x5D9FE9 … vehiclePipe.cpp:5315` | `hook-inventory.md` §A `vehiclePipe.cpp:5378` | 5378 (`vehiclePipe.cpp:5378 InjectHook`) |
| C-R8 | `docs/ini_map.md` verdict **OK** for `effectsEnable`, `fireFx*`, `shadowFilterQuality`, `shadowBlendMode`, `waterReflectionFarClip` (consumers listed = `main_config.cpp` parse+save only) | `spec-match-audit.md` I6: those fields have **0 render consumers** → inert knobs | both rows are factually right but the verdicts disagree in meaning: `OK` = "parsed + defaulted", not "works". Recommend an `INERT`/`PARSED-ONLY` verdict class in `ini_map.py`, otherwise the machine map masks the spec gap (see G-R2/G-R4) |
| C-R9 | `AGENTS.md` "postfx*.cpp (43 TUs)" / `source-coverage-map.md` "42 + postfx.cpp" | `find src -name 'postfx*.cpp'` = **36** | 36 (postfx slim landed 12-23 per `MASTER-TODO.md:732`; the two counts predate it) |
| C-R10 | `source-coverage-map.md` §1 "`Config` (354 fields)" | `spec-match-audit.md` §0 "38 fields (of 340)" | unreconciled — not re-counted here (mechanical field count unreliable: 433 `;` in the struct incl. comments); flagged for the config lane |

### R4. Spec gaps (LA-1992 items neither code nor docs cover)

| # | Gap | Evidence |
|---|---|---|
| G-R1 | **Shadow "Map" mode (`shadowMode=3`)** — code has only TODO scaffolding, no doc defines the mode | `shadows.cpp:209,240,263,278,295,296,479` `TODO(hook) M3/M5`; registered as MISSING in `spec-match-audit.md` §1.1 but **no plan/report owns the design** (not in `MASTER-TODO`, `sun-shadow-design.md` covers only the current single cascade) |
| G-R2 | **`[Effects]` stack** (`effectsEnable`, `fireFx*`, `smokeFx*`, `emberFx*`) — parsed + menu rows, zero render consumers | `spec-match-audit.md` I6; `particles_gpu.h:15,155` BACKPORT-TODO; no doc states intended behaviour or the hide/wire decision; `ini_map.md` even verdicts them **OK** (C-R8) |
| G-R3 | **SSS / hair / skin / vegetation enhancement keys** (`sss*`, `hair*`, `skin*`, `vegetation*`) — same inert class | `spec-match-audit.md` §1.1; menu copy still sells them as features (`menu_sections.cpp:133-134`, lane-B C9); no design doc |
| G-R4 | **Shadow quality knobs** (`shadowFilterQuality`, `shadowBlendMode`, `shadowDecalPass`, `shadowStatic`) — parsed, saved, menu rows, 0 consumers | `spec-match-audit.md` §1.1/I6; masked by `ini_map.md` "OK" (C-R8) |
| G-R5 | **`waterReflectionFarClip`** — same inert class | `spec-match-audit.md` I6; `ini_map.md:346` "OK" |
| G-R6 | **4 user-facing levers with no menu row** — decision (INI-only vs UI) documented nowhere as a decision | `source-coverage-map.md` §4, `spec-match-audit.md` P2.5: `grassInstancing`, `legacyFaithful` (the master parity switch — unreachable from UI), `reflectionMode`, `tagsBuildingPipe` |
| — | *not gaps (already registered):* GTA5 pipeline stub (`gta5-mode-program.md` + `gta5_mode.cpp:2`), `depthhook`/`depthPrepass` deferral (`MASTER-TODO.md:275,283,630`), `modeManager` stub (`MASTER-TODO.md:297`), inert `ragdollEnable` (lane B D3) | verified present |

---

## Shader tree correlation

Scope: `shaders/` = 98 `.hlsl` + 10 `.hlsli` (ps/ 68, vs/ 19, root 4, include/ 7 + gta5/ 1),
117 `.cso` in `resources/cso/`, 104 `RCDATA` rows, 105 `IDR_*`, 8 stray `.cso` committed inside
`shaders/`. Cross-refs: `deep-audit-shaders.md` (DA7, 12-20), `dead-shader-resources.md` (12-31,
**re-verified this lane: 4 dead `IDR_*` = 0 `src/` refs each ✓, `IDR_SKINPBR` = 1 commented ref ✓,
13 unembedded CSOs = exact match ✓**, `IDR_GRASSPS`/`IDR_NEOVEHICLEONEVS` raw `FindResource` ✓),
`shader_variants.cpp` (self-documenting table), `fast_build.py` multi_entry (canonical entry list),
`docs/ini_map.md` (shader-affecting keys — no contradictions found beyond C-R8's verdict semantics).

### S1. Stray shaders / entries

- **No zero-doc shader files** — even the thinnest (`VelocityReconstruct.hlsl`, 3 hits) is covered
  by `deep-audit-postfx-passes.md` (purpose: depth→velocity for SMAA-temporal/motion-blur) and two
  plans. `VehiclePBR_GTA5.hlsl` (3 hits: quality-tiers, upgrade-ladder, dead-shader) is compiled
  but unembedded and deliberately not in multi_entry (`fast_build.py` comment: no IDR, `gta5_mode`
  stub) — documented.
- **Doc claims an entry that does not exist**: `main_envCar` (`docs/Vehicle Pipeline.md`, D-R4).
- **Doc claims entry counts that do not match**: `buildingPipePS` 5→**6** (D-R3), `vehiclePipeVS`
  10→**9** (header comment `vehiclePipeVS.hlsl:2-4` lists 9; `Shader Architecture.md` says 10),
  `stochasticBuildingPS` "3 entries" presented live though the file is never compiled (D-R3).
- **Undocumented-in-root-docs shader feature**: `waterStyle=3`/`main_gta5` (RS2).
- Never-compiled sources (register exists in `dead-shader-resources.md` §C): `stochasticBuildingPS.hlsl`,
  `unifiedPipe.hlsl` — but `Shader Architecture.md`/`Building Pipeline.md` still present them as live (D-R1/D-R3).

### S2. Dead / stale shader docs

`docs/Shader Architecture.md` (whole-tree stale → banner), `docs/Building Pipeline.md` §Merged +
PBR row (fixed), `docs/Vehicle Pipeline.md` §Shader Consolidation (banner), `docs/VehiclePBR Modern.md`
register table (fixed), `deep-audit-shaders.md` §5/§6 (banner; counts and three liveness claims
superseded). Verified-correct and left alone: `dead-shader-resources.md`, `q29-shader-bounds-proof.md`
(register map `:65` matches the shader exactly — now the best register doc in the repo),
`docs/Glass Shader.md` c22/c23 rows (match `Glass_Vehicle.hlsl:30-31`; completeness addendum added),
`docs/Shader Architecture.md`'s `VehiclePBR_Modern` "7 entry points" claim (matches fast_build),
`AGENTS.md` resource-ID table (203/211/238/239/240 all match `resource.h` ✓).

### S3. Register-map contract risks (P0 — doc map ≠ HLSL; silent-bug class)

Doc claim vs actual file:line (shader is truth):

| Doc : line | Claim | Actual (file:line) | Risk |
|---|---|---|---|
| `AGENTS.md:77` | PS `c0` = `surfProps {ambient,0,diffuse,prelit}` | register **deleted** — `VehiclePBR_Modern.hlsl:104-107` | uploader/writer may re-add a reader expecting old layout |
| `AGENTS.md:79` | PS `c2` = `eyePos` | deleted — `:104-107` (eye now `c25-c27` view basis) | same |
| `AGENTS.md:81` | PS `c4` = `cloudShadow` | deleted — `:104-107`; C++ upload of c4 flagged by DA7 #6 (re-verify: `vehiclePipe.cpp` mid-edit) | same |
| `AGENTS.md` VS list | "c24-c27 world matrix" for vehiclePBRVS | `world` = **c30-c33** — `vehiclePipeVS.hlsl:57` (+ comment `:60-63`: "c22..c29 otherwise unused by main_vehiclePBR") | wrong-constant write to vehicle VS |
| `AGENTS.md` VS list | "c29 shader params (color scale)" | **not declared** in either `buildingPBRVS.hlsl` (0 hits) or `vehiclePipeVS.hlsl`; only the legacy building family declares it (`sphereBuildingVS.hlsl:6`, `ps2BuildingVS.hlsl:6`, …) | dead upload documented as live |
| `AGENTS.md` VS list | "c36 eye position" for vehiclePBRVS | vehiclePBRVS `eyePos` = **c34** (`vehiclePipeVS.hlsl:58`); c36 is buildingPBRVS's eye (`buildingPBRVS.hlsl:28`) | wrong register |
| `AGENTS.md` VS list | "c30-c31 day/night, c32-c35 texmat" | buildingPBRVS only (`buildingPBRVS.hlsl:24-26`); in vehiclePBRVS **c30 = world** — collision if someone "fixes" c30 per the AGENTS list | **silent matrix corruption** |
| `AGENTS.md` VS list | (missing) | `buildingPBRVS` also declares **c38 `envmat`** (`buildingPBRVS.hlsl:33`) | undocumented upload target |
| `VehiclePBR Modern.md:37,39,41` | c0 / c2 / c4 rows | deleted registers (above) | same as AGENTS rows |
| `VehiclePBR Modern.md:47` | `c22 = {glossiness, specularF0, specTint, **envFresnel**}` | `pbrParams.w = **metallicness**` — `VehiclePBR_Modern.hlsl:61,:501-521`, contract `pipelinecommon.cpp:54-56` | semantic mismatch on a per-draw upload |
| `VehiclePBR Modern.md:11` | "ps_2_0 (legacy entry points compiled separately)" | all 7 entries `ps_3_0` (`fast_build.py` multi_entry) | wrong profile assumption |

Upload-side (DA7 #6, still the standing warning — **re-verify after the unbuilt batch**, since
`vehiclePipe.cpp`/`pipeline_lights.cpp` are `git M` right now): water PS `c7` uploaded but not
declared; glass PS `c0` uploaded but not declared; vehicle PS `c4`/`c29` uploaded but not declared;
`SMAA_Temporal` c3.x/y uploaded, unread. Same-register-different-layout-per-entry (`c22/c23`)
remains safe **only** because `pipeUploadPBR` uploads per draw (`pipelinecommon.cpp:60-66`).

### S4. fixA / fixB / ACES doc-update check (requested)

- **Fix B headroom blend**: `fixB-yellow-dayclip.md` cites `buildingPBRVS.hlsl:104-146`; headroom
  blend verified present (`:115-121` comment, `:140-143` code `head = 1.0 - pre; addUsed = min(add,
  head*head/max(add,1e-7))`) — cite consistent, doc updated ✓.
- **Fix A wheel clip**: `fixA-vehicle-pipeline.md` exists and covers wheel alpha/veto; its
  `vehiclePipe.cpp:5250-5266` cites target a `git M` file (12-31 edits) — **not re-verified**, drift likely.
- **ACES §1-13**: tonemap side verifies (`Tonemap.hlsli:335-336` `kTonemapRangeLo=0.28`,
  `Hi=0.46` = doc's `(sceneLuma−0.28)/0.18` ✓; `TonemapLUT` c5-c9 contract matches
  `postfx_newfx.cpp:171-175` ✓; `Tonemap.hlsli:314-321` slew contract ✓). The
  `postfx_colourfilter_modern.cpp` line cites are already drifting under the concurrent
  unbuilt-batch lane (D-R12) — the doc is being actively maintained; leave to its owner.

### S5. Register-upload cross-check spot samples (fresh, this lane)

| Pair | Result |
|---|---|
| `pipeUploadPBR` layout comment `pipelinecommon.cpp:50-56` vs `VehiclePBR_Modern.hlsl:61,:501-521` | ✓ match (`{glossiness, specular, specTint, metallicness}`) |
| `buildingPBRVS` c0/c4/c5-c11/c12-c18/c19/c20/c24-c27/c30-c31/c32-c35/c36 vs `AGENTS.md` VS list | ✓ all present; **c38 extra**, c29 absent (AGENTS wrong) |
| `Glass_Vehicle` c22/c23 vs `Glass Shader.md` | ✓ match |
| `shader_variants.cpp` table vs `Resource.rc` vs `fast_build.py` multi_entry (VehiclePBR 7, vehiclePipeVS 8, Water 4, PipeChain+5, Bloom 4, DOF 4, terrainSplat 1) | ✓ consistent — `shader_variants` is the one doc-like surface that never disagreed with the tree |
| `IDR_TERRAINSPLATPS` (207) embedded `Resource.rc:123` + variant row `:127` + loader `bld_variants.cpp:272` | ✓ live (DA7 said dead) |

### R7. Cleanup applied (lane A)

| File | Edit |
|---|---|
| `docs/reports/spec-docs-correlation.md` | this render/shader half (new; lane B's core half preserved below) |
| `docs/Shader Architecture.md` | dated supersession banner (ghost files, wrapper claim, entry counts, ps_2_0, fix_build.py) |
| `docs/Building Pipeline.md` | banner + PBR row/Render-Flow fixed to `buildingPBRVS` (xbox = load-failure fallback) + "5→6 entry points" + `main_terrainSplat` row + stochastic file marked dead |
| `docs/Vehicle Pipeline.md` | banner (`main_envCar` ghost entry, wrapper-redirect claim, `mobileVehiclePipe*` names) |
| `docs/VehiclePBR Modern.md` | banner + c0/c2/c4 rows struck + profile line corrected to all-`ps_3_0` |
| `docs/reports/deep-audit-shaders.md` | superseded-claims banner (counts, TonemapLUT, terrainSplat, main_gta5, moved helpers) |
| `docs/reports/source-coverage-map.md` | render/shader errata addendum appended to lane B's errata block (§5 counts, buildingPipePS row, LOC, postfx TU count, hook line 5315→5378, Config-field conflict) |
| `docs/File Inventory.md` | banner numbers corrected (hooks 107→≈214, INI keys 325→363) |
| `docs/Forward Plus Rendering.md` | 11 stale line cites re-anchored (`fp_internal.h:9-14`, `fp_cull.cpp:13`, `VehiclePBR_Modern.hlsl:320/:415-422`) + refresh note |
| `docs/Water Rendering.md` | addendum: `waterStyle` 0-3 selector + `main_gta5`/`Water_GTA5` (RS2) |
| `docs/Glass Shader.md` | addendum: full register list c1/c12/c22/c23/c25-c28/c46 (RS3) |
| `docs/INDEX.md` | router row for this report |
| *not edited (reported instead)* | `AGENTS.md` (lane-owned, D-R11), `aces20-official-alignment.md` + any cite into `git M` render files (concurrent lanes, D-R12) |

Footer: `Fix type: docs correlation (render + shaders) | Duration: ~55 min | Files: docs/reports/spec-docs-correlation.md, docs/Shader Architecture.md, docs/Building Pipeline.md, docs/Vehicle Pipeline.md, docs/VehiclePBR Modern.md, docs/reports/deep-audit-shaders.md, docs/reports/source-coverage-map.md, docs/File Inventory.md, docs/Forward Plus Rendering.md, docs/Water Rendering.md, docs/Glass Shader.md, docs/INDEX.md`

---

## Core/race/extras/world half

Date: 2026-12-31 · Lane B of 2 (codebase ↔ docs correlation, core/race/extras/world/entities/rw/tools).
Read-only on code; writes only `docs/**` (this file + surgical fixes listed in §6).
Method: structure-first per subsystem — file inventory each of `src/core/` (40 files, 33.6k LOC),
`src/race/` (33 files: 16 `.cpp` + 17 `.h`, 11.5k), `src/world/` (4 files, 2 TUs),
`src/extras/` (11 files, 5 TUs), `src/entities/` (12 files, 5 TUs), `src/rw/` (16 files, ~4.5k),
`tools/` (62 files excl. `__pycache__`); cross-checked against the existing inventories
(`source-coverage-map.md`, `spec-match-audit.md`, `hook-inventory.md`, `receipt-catalog.md`,
`docs/ini_map.md`, `menu-row-gaps.md`, `docs/INI Configuration.md`, `docs/INDEX.md`) instead of
re-deriving them; every claim below was re-verified against the tree with the grep/line shown.

---

### 1. Stray features (in code; not described as features in any doc)

| # | Feature | Where | One-line purpose | Status |
|---|---|---|---|---|
| S1 | **`Underground_Core` ASI event bridge** | `src/core/main_hooks.cpp:184-190` (register), `:430-431` (module probe), `:443-445` (`EVENT_INITPOSTEFFECTS`) | If `Underground_Core` is loaded, register `EVENT_BEFORE_RENDERSCENE` / `EVENT_AFTER_RENDERSCENE` / `EVENT_INITPOSTEFFECTS` callbacks instead of intercepting `0x53EABF` / `0x5BD779` | One incidental mention only (`hook-inventory.md:74`, as the alternative path for 0x5BD779); no doc describes the bridge, the scene-event pair, or which path wins when both modules are absent |
| S2 | **MoonLoader runtime branch** | `src/core/main_hooks.cpp:435-455`; `g_hasMoonLoader` at `main.cpp:33`; `main_internal.h:42` | Detect `MoonLoader.asi`; when present **skip** the `InitialiseGame` hook (`0x748CFB`) and install deferred hooks immediately | Only noted inside `hook-inventory.md:75` and `regression-comparison.md:73`; `SDK Dependencies.md:94` still said "Planned" (fixed in §6) — no design doc describes the branch or its log lines |
| S3 | **17th preset `Vanilla+QoL`** | `src/skygfx.h:290` (`NUM_PRESETS`), `presets_table.cpp:4-23` | "Basically-vanilla + PC QoL fixes" preset appended after `Vanilla` | Docs say "16 presets" in three places (see §2 D5) |
| S4 | **Race R12/R13/R14 modules are never ticked** | `race_ai.cpp` (RaceAi_Tick), `race_opponents.cpp` (SpawnForRace/Cleanup), `race_rubberband.cpp:312` (RaceRubberband_Update) — only read-only getters are used by `race_results.cpp:220,226,237` | AI path-follow, opponent ownership, rubberband — all exist with receipts, but nothing calls their tick/spawn/update in `race_modes` / `race_hooks` / `main_hooks` | The three modules' own reports say "not wired" (`race-R14-rubberband.md:69`, `race-R12-opponents.md:24`) but **no doc states the consequence**: the menu knobs `raceOpponentsEnable`, `raceRubberbandEnable`, `raceRubberbandStrength`, `raceDifficulty` are inert at runtime despite having a grep-able consumer. `spec-match-audit.md` I6 ("inert knobs") therefore misses them |
| S5 | **Race R19 rewards ledger undocumented** | `race_rewards.cpp/.h` (451 LOC) | Report-only cash/car/series reward ledger on race finish, `[Race] reward …` receipts | Cited report `race-R19-rewards.md` did not exist (dead citation). Stub report written (see §6) |
| S6 | **`ragdollEnable` still in the live INI but dead in code** | `docs/ini_map.md:241` (DEAD verdict) vs `MASTER-TODO.md:450` (rows removed) | leftover from the removed ragdoll/Bullet feature | Machine map already flags it; `DEBUG_PROTOCOL.md:43` still recommended it (fixed in §6) |

---

### 2. Dead docs (doc claims stale / wrong vs code)

| # | Doc | Claim | Reality (evidence) | Disposition |
|---|---|---|---|---|
| D1 | `docs/Debug Tools.md` | F4 toggles the debug menu; `src/Core/debugmenu_ui.cpp`; crash handler = "smart crash recovery with auto-fixes, NULL CColModel detection, model info refcount fixes" | F4/F7 are **commented out** (`debugmenu_ui.cpp:1555-1556`); menu = **Ctrl+4** (`main_scene.cpp:1563-1564`); F9 = standalone overlay (`debugmenu_ui.cpp:1564`); F8 = console (`main.cpp:590`); path is `src/core/`; `crashhandler.cpp` has **0** `CColModel` refs — it is a VEH/minidump filter | **Fixed** (§6) |
| D2 | `docs/Performance Tuning.md:60,74,76,88,90` | tune with `smaaPreset=1/3`, `unifiedEnable=0/1` | `smaaPreset` = 0 hits in `main_config.cpp` (padding `skygfx.h:455`); `unifiedEnable` = 0 hits in `src/` (pipeline is `pipeline=`) | **Fixed** (note block added, §6) |
| D3 | `docs/DEBUG_PROTOCOL.md:43` | bisect with `ragdollEnable` | key has no consumer (`ini_map.md:241`) | **Fixed** (§6) |
| D4 | `docs/Build System.md` (§Overview, §Requirements, §Build Command, §Shader Compilation — pre-fix line 6, 58, 69, 75) | "`fix_build.py` handles everything"; `python tools/fix_build.py`; `python 3 (for fix_build.py)`; shader example `/T ps_2_0` | `fast_build.py` is the entry (AGENTS.md §Build); `fix_build.py` docstring still points at `src/normalmap.cpp` / `src/config.cpp` / `src/normmap_stubs.cpp` (pre-`src/rw` split); `tools/build.bat` + `compile_shaders.bat` `cd` to `E:\dev(dave)\skygfx_plus_expIV` (dead path); all entries are `ps_3_0`/`vs_3_0` | **Fixed** (§6) |
| D5 | `docs/Implemented Features.md` | 16 presets; SMAA "4-level quality" + predication; SSS/skin/hair/veg enhancement "implemented"; config profiles `skygfx.1.ini - skygfx.9.ini`; `fix_build.py` | 17 presets; `smaaPreset`/`smaaPredication` not parsed (`skygfx.h:455-457`); those keys have **0 consumers** (`spec-match-audit.md` I6); slot files are `skygfx%d.ini` → `skygfx1.ini…` (`debugmenu_ui.cpp:2165`) | **Fixed** (inline flags + status banner, §6) |
| D6 | `docs/SDK Dependencies.md:94` | "MoonLoader / Lua (Planned)" | runtime probe + `InitialiseGame` skip shipped (`main_hooks.cpp:435-455`) | **Fixed** (§6) |
| D7 | `docs/Three-Codebase Comparison.md:64` | "Game preset definitions (16 presets)" | 17 (`skygfx.h:290`) | **Flagged** (see §3 C5; doc not edited — it is a historical comparison) |
| D8 | `docs/File Inventory.md:3` | link `source-coverage-map.md` | broken relative path | **Fixed** (§6) |
| D9 | `docs/reports/source-coverage-map.md:257,396` | "no `docs/ini_map.md` exists" | `docs/ini_map.md` exists (435 lines, 363 keys) | **Fixed** (errata block, §6) |
| D10 | `docs/MASTER-TODO.md:471` vs `:428` | "no R19 report on disk" vs "R19 wired + report listed" | report was missing | **Fixed** (report created + banner, §6) |
| D11 | `src/race/race_rewards.h:15` (code comment, can't edit) | "`race_progress.h` is NOT in the vcxproj yet" | both TUs in `build/skygfx.vcxproj:336-338` | Flag for code owner |
| D12 | `src/core/main_ped.cpp:7` (code comment) | cites `main.cpp:171` for the `dual && hasAlpha && zwrite` gate | `main.cpp:171` is now an unrelated `extern` after the main.cpp split | Flag for code owner |
| D13 | `docs/MASTER-TODO.md` §"Remaining lanes R07–R11" vs landing tables; "29→30 sections" | stale | R07–R10 landed; `MENUNAV_SECTION_COUNT = 31` (`menu_core.h:179`) | **Fixed** (banner, §6) |

---

### 3. Contradictions (doc ↔ doc, doc ↔ code) — pick one source of truth

| # | Claim A | Claim B | Truth in tree |
|---|---|---|---|
| C1 | INI keys: "341 reads / 325 unique" (`source-coverage-map.md` §4) | "save 353 / load 359" (`spec-match-audit.md` §3.2); "363 keys" (`docs/ini_map.md`) | Recount from `main_config.cpp`: `readIniFile` body `1222-3295` → **322 unique `"Section","key"` pairs**; `saveConfigTo` `3470-4060` → **315**. Three incompatible numbers across docs → make `docs/ini_map.md` canonical |
| C2 | `readIniFile` `:960-2837`, `saveConfigTo` `:2910-3454` (`source-coverage-map.md` §1) | `1222-3294` / `3470-4051` (`spec-match-audit.md` §3.2) | Actual definitions: `readIniFile` at `main_config.cpp:1222`, `saveConfigTo` at `:3470`. A is stale |
| C3 | Hooks: 138 calls / 107 unique / 22 documented (`source-coverage-map.md` §2) | ≈214 unique addresses enumerated (`hook-inventory.md` §0) | `hook-inventory.md` is the enumeration of record and already says it supersedes §2 — fine, but §2 headline still reads as authoritative |
| C4 | Tools: "46 `.py` + 11 non-Python = 57 files" (`source-coverage-map.md` §6, `tools-dedupe.md` §0) | — | Actual (excl. `__pycache__`): **51 `.py` + 11 non-Python = 62 files** (`_archive/` holds 24 of the `.py`) |
| C5 | 16 presets (`Implemented Features.md:73`, `Three-Codebase Comparison.md:64`, `File Inventory.md:30`) | 17 presets (`menu-simplify-M2-native.md:51`, `native-menu-a4-presets.md:30`) | 17 (`NUM_PRESETS` at `skygfx.h:290`) |
| C6 | Native menu sections "29→30" (`MASTER-TODO.md:461`, `menu-R23-race-world-section.md`) | `MENUNAV_SECTION_COUNT = 31` (`menu_core.h:179`) | 31 sections (0..30; 29 = Race & World `menu_sections.cpp:191`, 30 = UI Settings `:195`) |
| C7 | "World asset packs / Race R01–R28 — SHIPPED, wired per MASTER-TODO" (`spec-match-audit.md` §1.1; `MASTER-TODO.md:486`) | R12/R13/R14 "not wired into runtime" (`race-R14-rubberband.md:69`, `race-R12-opponents.md:24`) | Code agrees with B (no callers of `RaceAi_Tick`/`RaceRubberband_Update`/`RaceOpponents_SpawnForRace` outside their own TUs) |
| C8 | `MASTER-TODO.md:486` "P0/P1/P2 landed" lists R01–R04/R06/R18/R28 | plan §9 `docs/plans/mcla-sa-definitive-edition-plan.md:405-444` defines R05/R16/R22/R25/R29/R30 as report-only wave checks | No report file for any of the six exists (see §4 G1) |
| C9 | `menu_sections.cpp:133-134` SSS section copy: "Subsurface scattering plus the skin material enhancement" | `spec-match-audit.md` §3.2: `sss*`/`skin*`/`hair*` keys have 0 consumers | Same file's Shadows section (`:170-172`) *does* label its surface "inert in this tree" → inconsistent menu-copy honesty; recommend labelling SSS the same way (menu code owned by another lane) |
| C10 | `race_rewards.h:15`: progress not linked | `build/skygfx.vcxproj:336-338` | linked |
| C11 | `source-coverage-map.md` §4 "186 parsed keys not documented" | `docs/INI Configuration.md` now has 185 key rows incl. `[Race]`/`[World]`/`[General]` + "INI-only keys" | Doc was regenerated after the report; only 6 residual rows are marked NOT PARSED in place (`normalMapBuilding`, `normalMapDebug`, `normalMapDebugMode`, `smaaPreset`, `smaaPredication`, `smaaTemporal`) — those are intentional |
| C12 | `menu-row-gaps.md` row 5 corrects `normalMapPlayerOnly` to "HAS native-menu rows" | `source-coverage-map.md` §4 still lists it in the 14 no-row keys | Code has rows (`menu_core.cpp:250,253`) → the corrected list is 13 keys, not 14 |

---

### 4. Spec gaps (neither code nor docs cover them)

| # | Gap | Evidence |
|---|---|---|
| G1 | **Six plan items have no artifact at all**: R05 (P0 wave check), R16 (P3 leak/refcount wave check), R22 (P3 gate fail-closed audit), R25 (P4 menu count reconciliation), R29 (P6 QA soak matrix), R30 (P6 docs closeout). Plan `:409,429,435,438,443,444`; `ls docs/reports/race-*` has none of them and no doc records them as skipped |
| G2 | **R21 side-story wiring has no owner file and no report**: plan `:434` assigns `src/race/race_gate.cpp` / `race_series.cpp` — `race_series.*` does not exist (`ls src/race`); series data lives in `race_data.h` (`RaceData_ParseSeriesBuffer`) + `race_packs/base/series.ini` (R18 report). Tier chaining / final-championship availability is unspecified |
| G3 | **R19 rewards never touch progress/car ownership**: `RaceRewards_SetProgressHook` is never installed; no doc states whether `carUnlocked` / series points are persisted (open in `race-R19-rewards.md` §Open items) |
| G4 | **Third-party ASI integration surface has no owner**: `Underground_Core` event bridge (S1) and MoonLoader branch (S2) are neither in the LA-1992 spec nor in the doc set; nothing says which hook path is authoritative when both are absent/present |
| G5 | **Race-knob inertness is unregistered**: S4's four knobs (`raceOpponentsEnable`, `raceRubberbandEnable`, `raceRubberbandStrength`, `raceDifficulty`) are menu-editable but have no runtime effect; `spec-match-audit.md` I6 lists only `raceProgress` |
| G6 | **`tools/` has no purpose index** for 51 `.py`; `fibrodyslexia.py`, `proto.py`, `assets.py`, `ADS_2.0_Assistant.spec` have no purpose doc (`tools-dedupe.md` is a deletion audit; `AGENTS.md` covers 2 scripts) |

---

### 4b. Spec-gap closures (verified 2026-12-31, this lane)

Authoritative for the gaps below; verified against current source/shaders (not just prior reports).

| Gap | Verified status / spec content | Evidence (file:line) |
|---|---|---|
| G-R1 Shadow "Map" mode (`shadowMode=3`) | **IMPLEMENTED (single-cascade sun map, M5 landed).** `shadowMode=3` resolves to Map (not clamped to Contract): resolve logs `[Shadow] mode 3 requested: Map = contract + sun-map scaffold (M5, mapEnable=...)` and `SHADOW_MAP_IMPLEMENTED=1` gates live transitions. The facade composes `mapEnable = sunShadowEnable` and applies the shadow-style umbrella via `ShadowSys_Resolve` (`shadowStyle` auto/legacy/modern/mcla/gtaiv/gtav). The sun map is a CE fixed-box + XY-texel-snap, R32F + D24S8 pair, 4-tap hash-rotated Poisson PCF, SEH-guarded/fail-closed (`src/render/sunShadow.cpp`); casters: buildings (`buildingPipe.cpp`) + vehicle caster batch (`vehiclePipe.cpp`, gated on prepass/consumer). "CSM atlas" is reserved (`SHADOW_TIER_CSM`) — single cascade shipped. | `src/render/shadows.cpp:69,72,227,403`; `src/render/shadow_system.cpp` (resolver/receipt); `src/render/sunShadow.cpp` (R32F+D24S8, PCF, `SunShadow_SetQuality`); `docs/reports/shadow-system-mcla-rage.md` |
| G-R2 `[Effects]` postfx stack order | **Order (modern/PBR path, as wired).** `CPostEffects::ColourFilter_switch` (`src/render/postfx_colourfilter_switch.cpp`) is the frame postfx entry: it arms reset hook / cutscene gate / per-frame pipeline re-derive (`derivePipelineFromPipes`), captures screen size + whiteframe entry sample, then runs the pass chain. Verified call order in switch: `DrawSSAO_Overhaul()` (quarter-res SSAO) early, `DrawBloom()`, `ColourFilter_Modern(rgb1,rgb2)` (tonemap/grade core; frontbuffer re-synced after), then `DrawMotionBlur()`, `DrawHeightFog()`, `DrawGodRays()` (gated by config/scene). `CPostEffects::DrawFinalEffects` (`src/render/postfx_finaleffects.cpp`) runs late: SMAA (or FXAA3, mutually exclusive slot, SMAA wins) before ImGui, then ImGui debug menu, then YCbCr grading filter, overlays/UFB window end. `postfx.cpp` is residue (Grain_PS2/ReleaseDefaultPoolResources/Initialise). | `src/render/postfx_colourfilter_switch.cpp:45-120,145,351,373,538,547,554`; `src/render/postfx_finaleffects.cpp:45-120,221-236`; `src/render/postfx.cpp` |
| G-R3 SSS / hair / skin / vegetation handling | **Partially implemented (SSS blur only).** Implemented: ped SSS post-process blur is gated by `sssEnable` (master) + `sssPostProcessEnable` and reads `sssPostProcessStrength/Radius` + `sssAmbientBoost` in `chars_drawSSSBlur`. Not implemented / inert (parsed+saved, 0 render consumers): `skinWrapFactor`, `skinSpecularPower/Strength`, `hairAnisotropicPower/Strength`, `hairSSSStrength`, `vegetationSSSStrength`, `vegetationAmbientBoost`, `sss*Intensity` layer keys (read-to-track only) and retired `sssPostProcessThreshold`. Menu copy that sells SSS/skin as active is therefore overstated for the non-blur knobs (see spec C9; menu owned elsewhere). | `src/entities/chars_render.cpp:203-285` (real consumers); `src/core/main_config.cpp:2367-2414,2964,3047-3210` (reads/retired/inert tracking); `docs/Implemented Features.md` status note |
| G-R4 Shadow-quality knobs reference | **Present but inert as quality controls (no render consumers).** `shadowFilterQuality`, `shadowBlendMode`, `shadowDecalPass`, `shadowStatic` are parsed/clamped/saved in config and have menu rows, but `rg "shadowFilterQuality|shadowBlendMode|shadowDecalPass|shadowStatic" src/render` = 0 hits. Live shadow controls are `shadowMode`/`shadowStyle`/`sunShadowEnable`/`shadowDarkness`/`shadowBias*`/`shadowStencilVolumes`/`shadowPed`/`shadowVehicle` and the shadow-system/sunShadow path above. `ini_map.md` "OK" for the inert four means parsed+defaulted, not functional (same verdict-semantics issue as C-R8). | `src/core/main_config.cpp:2908-2916,3164,3651`; `src/render/` grep = no consumers; `src/render/shadow_system.cpp`, `src/render/shadows.cpp` |
| G-R5 `waterReflectionFarClip` wiring | **INERT / purged (no render consumer).** Read tracked only in config ("purged dead key (0 render consumers)"), no longer a live render input; a stale menu row still exists in `menu_sections.cpp` (UI drift) and a default appears in `menu_core.cpp`, but no `src/render` consumer. Truth = parsed-but-inert/dead, not wired to water reflection distance. | `src/core/main_config.cpp:2463-2465`; `src/core/menu_sections.cpp:541-542`; `src/core/menu_core.cpp:199`; `src/render` grep = no hits |
| G-R6 Four "no-UI" levers | **Closed in menu layer (2026-12-31 menu-parity sweep), with caveats.** `legacyFaithful`, `reflectionMode`, `tagsBuildingPipe`, `grassInstancing` now have rows per `menu-parity-gtav.md` (`menu_settings.cpp`), and `menu_core.cpp` defaults include `legacyFaithful`/`reflectionMode`/`grassInstancing`. Caveats (code truth): `reflectionMode` has no `Config` field (proxied to `vehiclePipe_get/setReflectionMode`); `tagsBuildingPipe` is a read-only/deprecated mirror of `buildingPipe`; `grassInstancing` is currently baked off in config (`c->grassInstancing = 0`, "purged dead key baked OFF", not written) so the row is a stored-preference/UI surface, not an active render toggle; `legacyFaithful` is a real master mode (applied in config overrides). | `docs/reports/menu-parity-gtav.md`; `src/core/menu_settings.cpp:84-105,1169-1184,1221,1263,1466`; `src/core/menu_core.cpp:125,199,208-212`; `src/core/main_config.cpp:1729-1735,2004-2011,2677-2678,2807-2809,4025` |

### 5. Noted, not fixed (out of this lane's write scope)

- Memory layers: `.serena/memories/project-status.md:1` self-marked STALE (2026-10-01);
  `.serena/memories/receipt-health.md` covers 10 tags vs ~400 in `receipt-catalog.md`; `.sadie/sadie.db`
  not re-synced after the 2026-12-31 doc wave. Owner: memory lane (not `docs/**`).
- `.serena/memories/` has 43 notes, 20+ dated Oct–Dec 2026 with no supersession banner.
- Code comments with stale cross-file line citations after the `main.cpp` split (D11, D12, and
  `main_ped.cpp:7`'s `main.cpp:171`); `.serena`/docs cite line numbers that other lanes are editing
  concurrently — re-grep before relying on any line.

---

### 6. Cleanup applied (this lane)

| File | Edit |
|---|---|
| `docs/reports/spec-docs-correlation.md` | this section (new file; render half owned by lane A) |
| `docs/reports/race-R19-rewards.md` | **new** — closes dead citation from `race_rewards.cpp:2` |
| `docs/File Inventory.md` | broken relative link → `reports/source-coverage-map.md` |
| `docs/Debug Tools.md` | hotkey table rewritten (Ctrl+4 / F9 / F8 / `keySwitch`), path `src/core/`, crash-handler description corrected |
| `docs/DEBUG_PROTOCOL.md` | `ragdollEnable` marked removed/dead |
| `docs/Performance Tuning.md` | key-status block: `smaaPreset` + `unifiedEnable` dead, pointer to `pipeline=` |
| `docs/Build System.md` | `fast_build.py` as entry, `fix_build.py` legacy, dead `.bat` wrappers, SM3.0 shader example, v143 |
| `docs/Implemented Features.md` | status banner; SMAA preset/predication, SSS/skin/hair/veg marked inert; 17 presets; `skygfxN.ini` naming; `fast_build.py` |
| `docs/SDK Dependencies.md` | MoonLoader section: runtime probe shipped vs Lua script planned |
| `docs/MASTER-TODO.md` | append-log banner with the known self-contradictions + pointer to current-state docs |
| `docs/reports/source-coverage-map.md` | errata block: ini_map.md exists, INI doc regenerated, 17 presets, tools counts, hook count superseded, INI-count conflict |

Footer: `Fix type: docs correlation (core half) | Duration: ~35 min | Files: docs/reports/spec-docs-correlation.md (new, §Core half), docs/reports/race-R19-rewards.md (new), docs/File Inventory.md, docs/Debug Tools.md, docs/DEBUG_PROTOCOL.md, docs/Performance Tuning.md, docs/Build System.md, docs/Implemented Features.md, docs/SDK Dependencies.md, docs/MASTER-TODO.md, docs/reports/source-coverage-map.md`
