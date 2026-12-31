# OpenEmber (OE) integration plan - fire/smoke for the D3D9 SM3.0 stack

OE10 lane. Date 2026-12-20. Read-only planning; no code edited.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs:
- OpenEmber facts from the dispatch brief (Rust/wgpu volumetric fire+smoke simulator;
  node-graph solver over 3D grids with advection/pressure/vorticity/buoyancy; 11 render
  passes; blackbody emission from temperature; emission ramp; soot smoke; scatter
  approximation; shadow march; turbulence/noise library of 9 profiles; particle puff
  simulation with soft sprites; flipbook/VDB/EXR export; MIT licence). Tagged **[P]**
  below - prior knowledge from the brief, not something in this tree.
- Our stack: D3D9 / SM3.0 only, Im2D sprite path, `particles_gpu` skeleton,
  `WaterProfile`-style parameter models, wave doctrine, INI+ImGui toggles,
  legacy-compat requirement.

All **[T]** claims are tree evidence with `file:line`.

---

## 0. Ground truth in this tree (what an OE port actually starts from)

1. **The GPU particle module exists but is inert and is not even compiled.**
   `particles_gpu.h:4-6` ("Still no hooks, no device state and no shader... nothing
   here draws yet"), `particles_gpu.cpp:349-350` (phase 2 = quad-batch render).
   `build/skygfx.vcxproj` lists `waterPipe.cpp` (`:193`) but has **no**
   `particles_gpu.cpp` entry in its `ClCompile` block (`:165-204`), and no file
   includes `particles_gpu.h` - so today it is dead source. Any OE milestone that
   builds on it starts with a P0 build-registration lane.
2. **The sprite path is FFP vertex pipe + a custom PS, by design.**
   `particles_gpu.h:13-16`: quad batch `D3DFVF_XYZRHW|DIFFUSE|TEX1` shaded by
   `WakeParticlePS`, "No custom VS: FFP vertex pipe + custom PS". This is the natural
   fire billboard path and it needs no vertex constants at all.
3. **The sprite flush is already hooked and state-shielded.**
   Flush draw sites are 0x70CF62 / 0x70CF9B and the post-fx TempBuffer draw is
   0x701FE9 (`spriteFlushShield.h:140-146`); the corona window owns 0x6FAEC0 /
   0x7002D0 / 0x700B6B (`coronaShield.h:29-33`). Capture/replay is layered L1 RW
   cache / L2 driver cache / L3 raw device (`spriteFlushShield.h:24-42`), and
   `pipeDeviceStateSet` is the sanctioned setter (`skygfx.h:1387`). Fire sprites
   ride this contract; they must never leave raw state behind.
4. **The `WaterProfile` pattern is the house parameter model.**
   `waterPipe.h:71-107` (profile fields with source-line tags), `:113-228`
   (constexpr per-style literals), `:233-265` (field enum, one bit per tunable),
   `:270-324` (override mask), `:327` (`static_assert` mask fits uint32). Config
   storage `skygfx.h:602-606`; hidden hex INI key parse `main.cpp:4337-4378`, save
   `main.cpp:5189`; menu rows `debugmenu_ui.cpp:3597-3606`; Water tab section
   `debugmenu_ui.cpp:4089-4091`.
5. **The existing "fire-adjacent" plumbing is the sprite/gpu-particle gate.**
   `gpuParticlesEnable` lives at `skygfx.h:876`, is parsed `main.cpp:4489-4490`,
   saved `main.cpp:5305`, has a menu row `debugmenu_ui.cpp:1692-1697`, a reset
   default `debugmenu_ui.cpp:2811`, and a preset write `presets.cpp:279`.
6. **Shader plumbing is uniform and must be extended deliberately.**
   Resource IDs in `resources/resource.h` (used range ends at 277, `:169`; the
   261-274 family is reserved, `:145-162`), RCDATA rows in `resources/Resource.rc`
   (e.g. `:71-75`), handles created in `CreateShaders` (`pipelinecommon.cpp:1056`,
   `makePS`/`makeVS` at `:919`/`:971`), multi-entry compile rows in
   `tools/fast_build.py:443`.
7. **Noise assets already exist and are shared on purpose.**
   `utilitynoise.cpp:1-26` bakes one RGBA tile (Perlin/Worley/white/blue) and
   `noise.h:23-63` exposes the CPU mirror + parameter-block upload; the
   optimization doctrine says to share ONE noise base across effects
   (`sm30-optimization-rules.md:53-54`).
8. **SM3.0 budgets are documented and binding.**
   `dx9-sm30-limits.md:9-23` (TL;DR), `:33` (224 ps constants), `:92-117` (slot
   costs), `:159-176` (gradient ops banned in varying flow control), `:178-195`
   (killer checklist); `sm30-optimization-rules.md:6-16`, `:18-30`, `:32-44`.
9. **The real build is the hand-maintained vcxproj, not premake.**
   `premake5.lua:1-39` is explicitly a decoy; `build/skygfx.vcxproj` is the build
   definition (`premake5.lua:7-8`).
10. **The tree is mid-multi-wave.** Active programs in `docs/MASTER-TODO.md:17-18`
    (30-lane fix program, ImGui full recovery) plus backport waves
    (`memory-bank/activeContext.md:8-10`). Hot files (`main.cpp`, `skygfx.h`,
    `debugmenu_ui.cpp`) are merge magnets - see the risk register.

### OE feature -> milestone map

| OE feature [P] | Where it lands here |
|---|---|
| blackbody emission from temperature, emission ramp | M1 (sprite PS), M6 (volume) |
| scatter approximation | M1 (single-scatter approx), M6 (in-volume) |
| soot smoke | M3 (layered flipbook), M4 (puffs) |
| particle puff simulation with soft sprites | M3 (visual), M4 (solver) |
| turbulence/noise library of 9 profiles | M1 (2-3 profiles), M5 (all 9) |
| shadow march | M6 only (needs a light/depth source; sprite-level fake in M1) |
| node-graph solver (advection/pressure/vorticity/buoyancy) | M4 reduced (buoyancy+vorticity), M6 full if perf allows |
| 11 render passes | collapsed to 1 sprite PS (M1), 1 smoke pass (M3), 1 raymarch pass (M6) |
| flipbook export | M3 consumes flipbooks at runtime |
| VDB/EXR export | offline only - never shipped at runtime (risk R9) |

---

## 1. Milestone ladder (M0 cheapest -> M6 hardest)

### M0 - Fire sprite parity: textures + OpenEmber look constants

- **Goal**: fire sprites drawn from the real fire particles with the OE look
  constants (emissive tint, emission ramp, size/rise), using the existing FFP
  sprite path - no custom shader yet.
- **Files touched**: `src/render/fire_gpu.h/.cpp` (new module, clone of the
  `particles_gpu` skeleton contract `particles_gpu.h:63-113`), fire texture harvest
  next to the existing TXD note (`particles_gpu.cpp:10-12`), `src/skygfx.h`
  (`Config` block near `:876`), `src/core/main.cpp` (parse near `:4489`, save near
  `:5305`), `src/core/debugmenu_ui.cpp` (row near `:1692`, reset registry near
  `:2811`), `src/core/presets.cpp` (near `:279`), `build/skygfx.vcxproj`
  (P0: register the TUs).
- **New INI keys**: `fireSpritesEnable` (0), `fireSpriteIntensity` (1.0),
  `fireSpriteScale` (1.0).
- **Acceptance criteria**: key 0 -> every entry point no-ops with zero device
  traffic (same gate shape as `particles_gpu.cpp:86-91`); key 1 -> a fire sprite
  appears for each vanilla fire particle with the vanilla blend mode, a documented
  A/B screenshot pair, and no crash when the TXD slot is missing (fail closed);
  texture objects are borrowed and never destroyed (`particles_gpu.cpp:198`
  doctrine).
- **Legacy path guaranteed**: vanilla `CEffects` sprites are always drawn; our
  sprite is an overlay unless a later key explicitly says replace, and the whole
  module is inert by default (stable-config rule, `particles_gpu.h:17-20`).
- **Effort**: 3-5 lane-days (the build-registration surprise is the risk).
- **Dependencies**: none - but P0 is adding `particles_gpu.cpp` + new TUs to
  `build/skygfx.vcxproj`.

### M1 - Upgraded billboard fire PS (analytic blackbody + noise + ember)

- **Goal**: replace the FFP look with a custom PS: temperature -> blackbody colour
  (analytic fit or a 1D ramp LUT), scrolling noise, ember sparkle, alpha shaping.
- **Files touched**: `shaders/ps/FireSpritePS.hlsl` (new),
  `shaders/include/FireCommon.hlsl` (new: blackbody/ramp helpers),
  `src/render/fire_gpu.cpp` (PS bind + constant upload in the quad batch),
  `resources/resource.h` (new ID in the free 278+ block, `:169`) +
  `resources/Resource.rc` (`:71-75` pattern), `tools/fast_build.py` (entry row near
  `:443`), `src/render/pipelinecommon.cpp` (handle + `makePS` near `:1056`),
  `src/core/debugmenu_ui.cpp` (rows), `src/core/main.cpp` (INI), `src/skygfx.h`.
- **New INI keys**: `fireShaderEnable` (0), `fireTemperature` (1200),
  `fireNoiseScale` (1.5), `fireNoiseSpeed` (1.0), `fireEmberRate` (0.2).
- **Acceptance criteria**: FXC `ps_3_0` compile clean; recorded slot count and
  texture-count in the lane report (`sm30-optimization-rules.md:58-63`), target
  <= 512 for portability (`dx9-sm30-limits.md:9-14`); when the PS handle is NULL
  the M0 FFP path still draws (`pipelinecommon.cpp:963` null-handle pattern);
  zero-length UV/noise inputs cannot make NaN (NaN renders black in SM3.0,
  `sm30-optimization-rules.md:46-49`); additive blend follows the RAGE premultiply
  contract quoted `main.cpp:1656-1657` and the CE `ONE/ONE_MINUS_SRC_COLOR` note
  `cryengine-particles-vfx.md:31-49,51-59`.
- **Legacy path guaranteed**: shader key 0 -> no PS bind; shader load failure ->
  FFP path; no raw state left behind (sprite shield contract
  `spriteFlushShield.h:24-42`).
- **Effort**: 4-6 lane-days.
- **Dependencies**: M0.

### M2 - Shared effect parameter model (`FireProfile` like `WaterProfile`) + INI/ImGui

- **Goal**: one data model for the fire look: structural mirrors (ramp model,
  scatter model, smoke model, ember model) plus tunables, per style, with an
  override mask, INI round-trip and a menu tab.
- **Files touched**: `src/render/fireProfile.h` (new, mirror of
  `waterPipe.h:71-327`), `src/skygfx.h` (`Config` near `:602-606`), `src/core/main.cpp`
  (hidden `fireOverrides=<hex>` next to `:4337-4378`, save next to `:5189`),
  `src/core/debugmenu_ui.cpp` (new section near `:4089`, lock markers per
  `:3597-3606`), `src/core/presets.cpp`, `src/render/fire_gpu.cpp` (consume the
  resolved profile).
- **New INI keys**: `fireStyle` (0), `fireOverrides` (hidden hex, empty),
  `fireIntensity` (1.0), `fireSoot` (0.5), `fireScatter` (0.5),
  `fireShadowStrength` (0.0).
- **Acceptance criteria**: save -> load -> identical mask and values; structural
  fields are not overridable (same rationale as `waterPipe.h:230-232`);
  `static_assert` field count fits the mask (`waterPipe.h:327`); menu lock marker
  appears when an INI value pins a field; profile resolution is pure and unit
  testable without a device.
- **Legacy path guaranteed**: mask 0 -> style defaults; style 0 is defined as the
  M1 default look, so nothing changes silently.
- **Effort**: 3-4 lane-days.
- **Dependencies**: M1.

### M3 - Layered flipbook smoke puffs

- **Goal**: 2-4 smoke layers per fire source, flipbook animated, soft-sprite
  depth fade, wind advection, drawn alpha over the fire.
- **Files touched**: `shaders/ps/FireSmokePS.hlsl` (new or a second entry in the
  fire PS), `src/render/fire_smoke.cpp` (new), `src/render/fireProfile.h`
  (smoke fields), `src/core/main.cpp` + `debugmenu_ui.cpp`, flipbook atlas harvest
  (same TXD lane as M0), `resources/resource.h/.rc`, `tools/fast_build.py`,
  `pipelinecommon.cpp`.
- **New INI keys**: `fireSmokeEnable` (0), `fireSmokeLayers` (3, clamp 1..4),
  `fireSmokeLife` (2.0).
- **Acceptance criteria**: layers drawn back-to-front with correct alpha; frame
  cost measured at 1080p and recorded; overdraw bounded by the layer clamp;
  smoke drifts with `CWeather__WindDir`/`CWeather__Wind` (same sources as
  `particles_gpu.cpp:243-257`); no state leakage across the flush.
- **Legacy path guaranteed**: key 0 -> no smoke pass at all; vanilla smoke
  particles untouched.
- **Effort**: 4-6 lane-days.
- **Dependencies**: M2 (profile), M1 (PS infra).

### M4 - CPU puff solver (`particles_gpu` phase 2) feeding the sprites

- **Goal**: a fixed-POD puff simulation (buoyancy, drag, wind, lifetime, size
  growth, optional vorticity) that produces the instances M1/M3 draw.
- **Files touched**: `src/render/fire_solver.h/.cpp` (new, or extend
  `particles_gpu.cpp`), `src/render/particles_gpu.h` (instance fields, staying POD
  like `:47-57`), `src/render/fire_gpu.cpp` (consume instances),
  `src/core/main.cpp` + `debugmenu_ui.cpp` + `presets.cpp`.
- **New INI keys**: `firePuffsEnable` (0), `firePuffBudget` (128, clamped
  `GPUPART_MIN_POOL..GPUPART_MAX_POOL`, `particles_gpu.h:37-39`),
  `firePuffUpdateHz` (30).
- **Acceptance criteria**: deterministic LCG (same seed -> same trajectory, LCG
  pattern `particles_gpu.cpp:58-71`); no heap allocation after init (fixed array
  `particles_gpu.cpp:42-43` doctrine); clamped dt (`particles_gpu.cpp:314-321`);
  no NaN over a 10-minute soak; solver cost recorded at the default budget.
- **Legacy path guaranteed**: solver key 0 -> M3 flipbook path unchanged.
- **Effort**: 6-8 lane-days.
- **Dependencies**: M3.

### M5 - Turbulence library port (9 profiles)

- **Goal**: the OE 9-profile turbulence library as shared HLSL + a CPU mirror,
  selectable per effect through the profile model.
- **Files touched**: `shaders/include/FireNoise.hlsl` (new),
  `src/render/utilitynoise.cpp` (CPU mirror next to `noise.h:49-56` generators),
  `src/render/fireProfile.h` (profile enum), `debugmenu_ui.cpp` (selector),
  `main.cpp` + `skygfx.h`.
- **New INI keys**: `fireTurbulenceProfile` (0, clamp 0..8),
  `fireTurbulenceStrength` (1.0).
- **Acceptance criteria**: every profile has a shader twin and a CPU mirror that
  agree numerically within tolerance; ALU hashes only, no `frac(sin(...))` chains
  (`sm30-optimization-rules.md:40-42`); per-profile slot delta recorded and inside
  budget; switching is live.
- **Legacy path guaranteed**: profile 0 is defined as the M1 noise; default 0.
- **Effort**: 5-7 lane-days.
- **Dependencies**: M2, M3.

### M6 - Raymarched volume (only if perf allows)

- **Goal**: a short raymarch (4-16 steps) through a low-res volume fed by the M4
  solver, with emission/scatter/shadow approximation - the only milestone that is
  a true OE render-port.
- **Files touched**: `shaders/ps/FireVolumePS.hlsl` (new),
  `src/render/fire_volume.cpp` (new), `src/render/postfx.cpp` (device-reset
  registration near `:5862-5979` if it owns default-pool RTs),
  `resources/resource.h/.rc`, `tools/fast_build.py`, `pipelinecommon.cpp`,
  `main.cpp` + `debugmenu_ui.cpp` + `skygfx.h`.
- **New INI keys**: `fireVolumeEnable` (0), `fireVolumeSteps` (8, clamp 4..16),
  `fireVolumeRes` (0 = half, 1 = quarter).
- **Acceptance criteria**: the perf gate is a hard gate - at 1080p on the target
  GPU, frame-cost increase <= 2 ms and no drop below the project baseline,
  otherwise the milestone ships disabled and this report records the number; the
  gradient rule is respected (`dx9-sm30-limits.md:159-176`); slots stay within the
  caps-gated budget (`:9-14`); default-pool RTs released on device reset; shadow
  march degrades to no-shadow when no depth/light source is bound.
- **Legacy path guaranteed**: key 0 -> the pass is never recorded; volume RTs are
  never created.
- **Effort**: 10-15 lane-days (perf-gated; may be closed as "not viable").
- **Dependencies**: M4, M5, and the M3 perf verdict.

---

## 2. The 20-lane split (one file family per lane)

Rules reused from the house 20-lane program (`visual-corruption-20-lane.md:1-4,34-35`):
writers get disjoint file scopes, no lane builds, the orchestrator reconciles and
builds once, readers are read-only. Wave execution: 8 lanes at a time, scaled to
the 50-agent doctrine. P0 lanes first.

| # | Lane | File family | One-line deliverable |
|---|------|-------------|----------------------|
| P0 | L01 | `build/skygfx.vcxproj` (+ `.filters`) | Register `particles_gpu.cpp` and every new fire TU/header so the module actually compiles. |
| P0 | L02 | `src/render/fire_gpu.h/.cpp` (new) | Module skeleton: POD state, caps probe, Init/Shutdown, one live gate - contract cloned from `particles_gpu.h:63-113`. |
| P0 | L03 | `src/skygfx.h` + `src/core/main.cpp` | Config block + parse/clamp/save of every fire INI key, one contiguous region (parse near `:4489`, save near `:5305`). |
| P0 | L04 | `src/core/debugmenu_ui.cpp` | Menu rows, one Fire section, and reset-registry entries whose defaults match `readIniFile`. |
| 1 | L05 | `src/render/fire_textures.cpp` (new) | Borrowed fire/smoke texture harvest from the game TXD (inventory first; never destroy - `particles_gpu.cpp:10-12,198`). |
| 1 | L06 | `src/render/particles_gpu.cpp` | Phase-2 quad-batch draw body with full state capture/restore (`:349-350` TODO). |
| 1 | L07 | `resources/resource.h` + `resources/Resource.rc` | New shader IDs in the free 278+ block and matching RCDATA rows (no renumbering). |
| 1 | L08 | `tools/fast_build.py` | `multi_entry` rows for every fire entry point (single-source, per-entry CSOs). |
| 1 | L09 | `src/render/pipelinecommon.cpp` | Shader handles + `makePS`/`makeVS` calls in `CreateShaders` (`:1056`). |
| 2 | L10 | `shaders/ps/FireSpritePS.hlsl` (new) | Billboard fire PS: blackbody + noise + ember, <= 512 slots. |
| 2 | L11 | `shaders/include/FireCommon.hlsl` (new) | Shared emission-ramp/blackbody helpers used by sprite, smoke and volume PS. |
| 2 | L12 | `src/render/fireProfile.h` (new) | `FireProfile` / `FireOverrides` data model mirroring `waterPipe.h:71-327`. |
| 2 | L13 | `src/core/presets.cpp` | Fire preset defaults written next to `gpuParticlesEnable` (`:279`). |
| 3 | L14 | `shaders/ps/FireSmokePS.hlsl` + `src/render/fire_smoke.cpp` (new) | Layered flipbook smoke pass (soft sprites, wind, depth fade). |
| 3 | L15 | `src/render/fire_solver.h/.cpp` (new) | CPU puff solver: fixed POD ring, LCG determinism, no heap. |
| 4 | L16 | `shaders/include/FireNoise.hlsl` (new) | The 9-profile turbulence library, hash-only. |
| 4 | L17 | `src/render/utilitynoise.cpp` | CPU mirror of the 9 profiles beside the existing noise generators (`noise.h:49-56`). |
| 5 | L18 | `shaders/ps/FireVolumePS.hlsl` + `src/render/fire_volume.cpp` (new) | Raymarched volume pass behind the hard perf gate. |
| 5 | L19 | `src/render/postfx.cpp` | Device-reset registration for any fire default-pool RT (`:5862-5979` path). |
| 6 | L20 | `docs/` + `CREDITS.md` + build/verify | Consolidated verification: build, FXC slot table, INI default audit, OE MIT attribution, regression matrix update. |

---

## 3. Risk register (ranked)

| # | Risk | Why it bites here | Mitigation |
|---|------|-------------------|------------|
| R1 | **SM3.0 slot limits** | 512 slots is only the guaranteed floor; blackbody fit + noise octaves + shadow taps can exceed it fast (`dx9-sm30-limits.md:9-14`). `pow`=3, `sincos`=8, `nrm`=3, cube `texld`=4 (`:92-117`). | Target <= 512 for the base PS; caps-gate heavy variants on `MaxPixelShader30InstructionSlots`; put the 1D emission ramp in a LUT texture instead of the analytic fit in the hot path; keep shadow march in M6 only. |
| R2 | **Constant budget** | 224 ps constants, no dynamic indexing in ps_3_0 (`dx9-sm30-limits.md:14,33`). FireProfile fields can silently eat the block. | One packed constant block (<= 8 registers) + a LUT texture; profile values resolved CPU-side once per frame; `static_assert` the count. |
| R3 | **Gradient-in-flow-control compile errors** | Per-layer smoke and per-step volume branches around `texld` with computed UVs are illegal (`dx9-sm30-limits.md:159-176`). | Hoist UV/derivatives, use `texldd`/`texldl` inside branches, branchless masks (`sm30-optimization-rules.md:21-30`). |
| R4 | **Fill rate / overdraw** | Fire is additive and smoke is multi-layer alpha: large screen coverage at 1080p is bandwidth-bound long before it is slot-bound. | Layer clamp 1..4, budget clamp, half-res smoke RT if needed, measure at 1080p, hard perf gate for M6. |
| R5 | **Texture memory** | A 4x4 512^2 RGBA flipbook atlas is ~4 MB per effect; multiple atlases plus the harvested TXD textures add up. | One shared atlas per effect class, cap 512^2, DXT5 where quality allows, borrow game TXD textures instead of copying. |
| R6 | **Merge conflicts with the current waves** | `main.cpp`, `skygfx.h`, `debugmenu_ui.cpp` are simultaneously touched by the 30-lane program and ImGui recovery (`docs/MASTER-TODO.md:17-18`, `memory-bank/activeContext.md:8-10`). | One writer per file per wave; land Config keys and menu rows as contiguous blocks; never renumber resource IDs (use 278+); unique shader filenames. |
| R7 | **Sprite-flush state corruption** | The flush boundary is SEH-sensitive and layers disagree on purpose (`spriteFlushShield.h:24-42`); a wrong restore corrupts every later sprite. | Draw only inside the shielded window, use `pipeDeviceStateSet` (`skygfx.h:1387`), never leave raw device state, add a bisect INI key like the shields have (`debugmenu_ui.cpp:1738`). |
| R8 | **Dead module surprise** | `particles_gpu.cpp` is not in the build today (`build/skygfx.vcxproj:165-204`), so its first compile may surface latent errors. | L01 is P0 and lands alone with a green build before any feature lane depends on it. |
| R9 | **Scope creep from offline OE features** | VDB/EXR export and the node-graph editor are offline tools; shipping them would violate the runtime budget and the legacy-compat requirement. | Explicit non-goal list: no VDB/EXR code at runtime, no graph editor, no Rust/wgpu dependency; only look constants, algorithms and profiles are ported. |
| R10 | **INI/menu default drift** | The reset registry (`debugmenu_ui.cpp:2811`) must mirror `readIniFile` defaults or resets lie. | L04 and L20 both audit the table; acceptance criterion in M2. |
| R11 | **Device reset / loss** | New RTs must be released before `Reset` (`postfx.cpp:5862-5979`). | L19 owns the registration; M6 acceptance includes a reset test. |
| R12 | **Licence hygiene** | OE is MIT [P]; our port must keep attribution. | `CREDITS.md` update in L20; MIT notice in every ported algorithm header. |

---

## 4. Recommended first wave (bounded)

Wave 1 = L01-L04 (P0): make the module build, give it a gate, wire the INI and the
menu with defaults that match. Nothing draws yet, so the wave is low-risk and
unlocks every later milestone. Wave 2 = L05-L09 (texture harvest + sprite draw +
shader plumbing), then M1 becomes a shader-only lane.
