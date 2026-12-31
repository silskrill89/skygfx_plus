# O5 - Vegetation / grass / tree performance evidence

Scope: `docs/reports`, `docs/artifacts`, `docs/plans`, `memory-bank` (plus `.serena/memories` where it duplicated a number). Read-only lane; no game runs, no profiling.

**PA1-PA10:** no such audit summaries exist in this tree. A case-insensitive search for `PA[0-9]`, `perf audit`, `performance audit` across `docs/` returns no matches. The only "PA" reference is the 2026-12-20 analysis-wave name "AN/SI/ST/PA" (`docs/MASTER-TODO.md:73`, `docs/plans/backlog-100.md:174`), with no PA numbers or summaries in the docs.

Classes below: **[M]** measured (an observed number), **[E]** documented estimate (no measurement method given), **[S]** structural/source fact (from code or spec, not a timing).

## Evidence table

| Claim | Number | Source |
|---|---|---|
| [M] FPS in the normal-map + experimental-postfx regression family (not vegetation-specific) | `~7.7 fps vs 23.8` | `memory-bank/activeContext.md:17`; `docs/MASTER-TODO.md:32`; `memory-bank/progress.md:72` |
| [M] HUD FPS in shot batch S4, flagged as a performance regression | `10 FPS` shown in HUD, compared against the `35 FPS` baseline | `docs/artifacts/shot-batch-S4.md:32`; baseline: `docs/artifacts/screenshot-catalog-2026-12.md:47` (`35 FPS`, build `B 12-18 05:02`) |
| [M] HUD FPS is not a stable perf signal on the same scene | `422 FPS` at 19:24:35, then `120-166 FPS` seconds later, then `30-56 FPS` in mostly black night frames; estimator averages a `500 ms` window | `docs/artifacts/intro-ui-analysis.md:71-76` |
| [M] Whole-scene HUD FPS in frames containing vegetation (not vegetation cost) | `80 FPS` (flat-yellow trees, `1V2Mg1CSa3`), `78 FPS` (`fQQ7FTBcON`), `48 FPS` (`MXpgRpFMLy`), `60 FPS` (flat-yellow lawn, `fz3dldtizl`) | `docs/artifacts/screenshot-catalog-diff.md:92-97` |
| [M] SSS blur texture fetches | `36 fetches` = 9 weights x 2 directions x (1 colour + 1 depth) | `docs/reports/deep-audit-shaders.md:181` (`SSS_Blur.hlsl:131-145`) |
| [M] SSS_Blur pixel-shader instruction slots (ps_3_0) | `338` measured 2026-12-20; `571` at 05:08 while another lane edited the file; stale table says `592` | `docs/SM3.0 D3D9 Limits and Restrictions.md:283, 322-324` |
| [M] Largest live PBR shaders, for context (not vegetation) | `VehiclePBR_Modern main` `1014` slots; `BuildingPBRPS main_building` `760` slots | `docs/SM3.0 D3D9 Limits and Restrictions.md:278-279` |
| [S] Dual pass multiplies transparent geometry draw calls | "Doubles draw calls for transparent geometry"; "2x draw calls for transparent geometry" | `docs/Performance Tuning.md:36`; `docs/PS2 to PC Porting Techniques.md:94` |
| [S] Grass draw path is per-plant, with no LOD chain | "CPU loop, one `RpAtomicRender` per plant"; "None - one model per plant, near/far alpha fade on CPU" | `docs/reports/rage-vegetation-terrain.md:259-260` (sourcing `PC_GrassRenderer.cpp:299-371, 422-460`, `GrassSystem.h:17-39`) |
| [S] `grassInstancing` toggle does nothing | default `0`; "No readers; even 1 only logs \"inert\"" | `docs/artifacts/parity-off-evidence.md:252` (sourcing `main.cpp:1467-1468`) |
| [S] Existing PERF timers cannot prove GPU cost | "`PERF [pass]` lines are CPU-side QPC timers only ... Under DXVK the GPU is async: a 0.00 ms line does NOT mean the pass is free." | `docs/DEBUG_PROTOCOL.md:47` |
| [S] Alpha-to-coverage cutout is unavailable by default | GTA SA runs without MSAA by default; 4-tap supersample can only average into alpha or dither | `docs/reports/rage-vegetation-terrain.md:343` |
| [E] Feature cost estimates (no measurement method in the doc) | SSS `+3-5%`; Dual Pass `+5-15%`; PS2 colour modulation `+2-3%`; env maps (512) `+25-40%`; SSAO 16-sample `+15-25%`; SMAA HIGH `+10-15%`, ULTRA `+15-20%`; GTA IV Forward+ `+20-35%` | `docs/Performance Tuning.md:27-39` |

No document gives a measured millisecond cost for any vegetation, grass, tree or SSS pass. The only per-pass numbers are shader fetch counts and instruction slots; the only FPS numbers are whole-scene HUD readings of uncontrolled captures.

## What is still unmeasured

1. **Per-plant grass cost** - ms/frame and draw calls at a fixed camera and density. No number exists; the path is one `RpAtomicRender` per plant (`rage-vegetation-terrain.md:260`).
2. **Tree pass cost** - `TreeAlpha.hlsl` cutout + wind VS isolated from the building pass. `TreeAlpha` has no measured slot count in the SM3.0 table.
3. **SSS GPU cost** - both the screen-space SSS blur and the vegetation-enhance path. Only 36 fetches / 338 slots are known; no ms, and `PERF` lines are CPU-side (`DEBUG_PROTOCOL.md:47`).
4. **`dualPassGrass` on/off delta** - expected to double grass draw calls (`Performance Tuning.md:36`), never measured here.
5. **`vegetationEnhanceEnable` / `vegetationSSSStrength` delta** - wired modern-only (`docs/artifacts/parity-matrix.md:246-248`), default `0` (`main.cpp:4057`), no cost figure.
6. **Grass LOD/billboard gain** - no LOD chain exists to measure; RAGE's LOD2 port is gated on draw calls being the bottleneck (`rage-vegetation-terrain.md:325-328`).
7. **Foliage fill-rate / overdraw** - alpha-tested cards, no overdraw capture exists.
8. **A/B protocol baseline** - the only regression pair (`~7.7 vs 23.8 fps`) is unattributed and its root cause is still open (`MASTER-TODO.md:32`). Any vegetation measurement should be taken on a fixed INI, fixed camera, fixed time/weather, with the HUD FPS treated as noise (`intro-ui-analysis.md:71-76`) and the profiler's GPU timers enabled (`profilerEnable` / `profilerGpuTimers`, `parity-matrix.md:735-736`).

## Candidate matrix rows

Effort scale from the source reports: S < 1 day, M 1-3 days, L > 3 days (`rage-vegetation-terrain.md:272`, `cryengine-vegetation-terrain.md:253`). "Verdict" is the visual/feature gap; cost is unmeasured for every row.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| V1 | Per-vertex grass sway + per-plant phase | per-plant `sin`, phase/amp from vertex colour (`grass.fx:682-697`) | per-vertex waves, speed x height (`ModificatorVT.cfi:761-763`) | rigid CPU matrix bend per plant (`PC_GrassRenderer.cpp:498-513`) | GAP - no phase, no per-vertex motion | M |
| V2 | Tree branch bend with painted stiffness | branch bend + 3 smoothed triangle waves, vertex alpha = stiffness (`trees_windfuncs.fxh:127-151, 205-223, 381-440`) | `_MainBending` + `_DetailBending` from vcol edge/phase/stiffness, ~30 ALU (`ModificatorVT.cfi:722-804`) | rigid object tilt or 2D noise translate (`motion_fx.cpp:166-205`; `ps2BuildingWindVS.hlsl:40-49`) | GAP - no per-vertex bend | M (CE) / M-L (RAGE) |
| V3 | Grass collision (player + vehicles) | player sphere + up to 4 vehicle capsules in VS (`grass.fx:704-741`) | none (physics foliage separate) | none | GAP - no interaction | M |
| V4 | Leaf translucency + tree cutout quality | SSTAA 4x supersample + translucency from alpha (`trees_common.fxh:1806-1967`) | plain `clip` + back-diffuse/transmittance (`Vegetation.cfx:654-818`) | ALPHAREF scale + PS clip (`TreeAlpha.hlsl:111-139`) | PARTIAL - cutout works, no translucency | S-M |
| V5 | Grass LOD / billboard chain | 3 LODs + billboards + VS distance fades (`grass.fx:805-1006`) | object-manager LOD (`Vegetation.cpp:777-789`) | none; CPU near/far alpha fade (`PC_GrassRenderer.cpp:299-371, 422-460`) | GAP - worth it only if draw calls are the bottleneck | M-L |

Perf note for V5: RAGE's compute batching (`BatchCS.fxh`) is not SM3.0-portable (`rage-vegetation-terrain.md:330-333, 341`), so the CPU per-plant loop is the ceiling unless the LOD/billboard path is added.

## Bottom line

- Zero vegetation-specific measurements exist. The only measured FPS delta in the project is `~7.7 vs 23.8 fps` for an unattributed normal-map/postfx regression, and the only SSS numbers are 36 fetches and 338 ps_3_0 slots.
- The `+3-5%` SSS and `+5-15%` dual-pass figures are estimates, not measurements - do not cite them as measured.
- Before any vegetation perf work, capture a controlled baseline (fixed INI/camera/time, `profilerGpuTimers=1`, repeated runs); the HUD FPS counter alone is demonstrably noisy.
