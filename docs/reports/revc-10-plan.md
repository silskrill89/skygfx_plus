# RC10 - particle overhaul integration plan (merged VC + SA + RAGE/CE + OpenEmber design)

Lane: RC10 (read-only planning). Date: 2026-12-20.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.
The only file written by this lane is this report.

## 0. Inputs and a missing one

Expected inputs: `docs/reports/revc-09-merge.md`, `oe-merge-design.md`,
`oe-integration-plan.md`.

Present in this checkout:

- `docs/reports/oe-merge-design.md` (OE7) - unified effects stack, T0/T1/T2 tiers,
  emitter/puff/volume data model, hook table, toggle structure, legacy guarantee, risk list.
- `docs/reports/oe-integration-plan.md` (OE10) - milestone ladder M0-M6, 20-lane split,
  risk register R1-R12, first wave recommendation.
- Supporting OE reports: `oe-inventory.md` (OE1), `oe-solver.md` (OE2),
  `oe-renderer.md` (OE3), `oe-particles.md` (OE4), `oe-turbulence.md` (OE5),
  `oe-our-fire.md` (OE6), `oe-fire-perf.md` (OE8), `oe-assets.md` (OE9),
  `oe-asset-pipeline.md` (OE12).
- Reference models: `rage-peds-vfx.md` (RGV8), `cryengine-particles-vfx.md` (CE11),
  `ReVC Shader System Reference.md`.

**`revc-09-merge.md` does not exist in this tree** - there is no `revc-*.md` file at all
(`docs/reports/` listing, this session). The merged design below is therefore
reconstructed from the two OE design documents plus the reference-model reports. If
RC9's merge report lands later, reconcile it against sections 2-4 of this plan; nothing
in the milestone ladder depends on wording that only RC9 could provide.

## 1. Ground truth (what the overhaul actually starts from)

| Fact | Evidence |
|---|---|
| No fire/smoke/explosion rendering code of our own; only state shields around vanilla effects | `oe-our-fire.md` §0 |
| GPU particle module is phase 1: POD ring pool, wake sampling, age/expire flush, no draw, no shader | `src/render/particles_gpu.h:4-6`, `:13-16`; `src/render/particles_gpu.cpp:349-351` |
| The module is **not in the build** - `build/skygfx.vcxproj` lists `spriteFlushShield.cpp:164`, `coronaShield.cpp:168`, no `particles_gpu.cpp` | `build/skygfx.vcxproj` (grep, this session) |
| Sprite flush is already hooked and state-shielded (0x70CF62 / 0x70CF9B / 0x701FE9) | `src/render/spriteFlushShield.h:140-146` |
| Corona/point-light producer window exists (0x6FAEC0 / 0x7002D0 / 0x700B6B) | `src/render/coronaShield.h:13-33`, `:71-75` |
| Effects-phase three-layer alpha repair exists and defers to the producer window | `src/core/main.cpp:2182-2288`, `:2296-2315` |
| RenderEffects boundary (0x53EAD3) and CPostEffects (0x7046E0) are already intercepted | `src/core/main.cpp:2294-2337`, install block `:5878-5900` |
| Existing toggles: `coronaBlendSwitch`/`coronaBlendShield`, `spriteFlushShield`, `effectsAlphaBlock`, `rwFixesEnable`, `gpuParticlesEnable` | `src/skygfx.h:848-850`, `:875-876`; parse `main.cpp:4454-4456`, `:4489-4490`; save `:5299`, `:5305` |
| No `[Effects]` section, no per-effect INI keys, no Effects menu tab | `skygfx.h` config block; `debugmenu_ui.cpp` Shields group |

Consequence: the overhaul has no rendering foundation to extend yet. It has a
**state-ownership foundation** (shields + window + effects sweep) and an **inert
simulation skeleton**. The plan must therefore start with build/config plumbing, then
a draw path, and only then look upgrades.

## 2. The merged design in one page

Five source models, one stack:

- **SA** - the producers: `g_fx.Render` (CEffects particles), `CCoronas::Render`,
  `CPointLights::Render`, `CClouds`, `CGlass`, `CWeaponEffects`, all inside
  `RenderEffects` (`main.cpp:2290-2293`), plus the Im3D TempBuffer
  (`main.cpp:81-84`) and the buffered-sprite flush.
- **ReVC** - the shader-system convention: HLSL compiled to CSO and embedded as
  RCDATA, handles created centrally (`ReVC Shader System Reference.md`;
  here `resources/Resource.rc`, `pipelinecommon.cpp` `CreateShaders`). ReVC itself
  has no dedicated particle shader - its particles are stock VC `CEffects`
  through librw fixed function / vs_2_0-ps_2_0.
- **RAGE** - the sprite semantics: additive is **opacity-premultiplied ONE/ONE**
  (`ptfx_sprite.fx:1577-1612`), soft particles fade alpha by squared depth delta
  (`:463-483`), coronas are cone-modulated with a dynamic z-bias (`Coronas.cpp:307-456`),
  and the lit-sprite path is normal-mapped (`rmptfx_litsprite.fx:133-148`).
- **CE** - the blend/alpha model: blend mode is a state enum resolved at draw time
  (`D3DFXPipeline.cpp:1426-1440`), additive in LDR is `ONE/ONE_MINUS_SRC_COLOR`
  (a soft-add), and per-vertex alpha both scales and clips the sprite
  (`Particles.cfi:844-850`).
- **OpenEmber** - the look and simulation ideas: puff model, rate/burst emission,
  cone spawn, forces, turbulence profiles, flipbook layers, bounded-volume
  raymarch with temperature-to-blackbody emission and single scatter.

Merged decisions this plan implements:

1. **One owner.** The effects stack is the single writer of sprite state in the
   effects phase. The existing `coronaShield` window + `spriteFlushShield`
   capture/close + `effectsForceAlphaBlock` are its backend, not competing owners
   (`oe-merge-design.md` §1, §5).
2. **Tiered emitters.** T0 billboard (merge tier), T1 layered flipbook, T2 raymarch.
   Each tier is independently switchable; the union is capped at +4 passes over vanilla.
3. **Blend policy.** Fire/glow: premultiplied additive (RAGE), with CE's
   `ONE/ONE_MINUS_SRC_COLOR` soft-add as an option. Smoke: alpha-test alpha.
4. **Bounded SM3.0.** Fixed loop bounds, no integer textures, no dynamic indexing,
   fixed pools, no heap in the frame path.
5. **Inert by default.** Every new key defaults 0; all off = vanilla, byte-for-byte.

## 3. Milestone ladder (ordered)

Effort scale (house style): **S** <= 1 lane-day, one file family; **M** = 2-4
lane-days; **L** = 5+ lane-days, needs a new render target or hook. Each milestone
is independently revertible and changes no existing INI key's meaning.

### M0 - Build registration and inert gate (P0)

- **Goal:** `particles_gpu.cpp` actually compiles in the real build, and the module
  stays inert with `gpuParticlesEnable=0`.
- **Files:** `build/skygfx.vcxproj` (+ `.filters`) - add the `ClCompile` row
  (the file is absent today, `oe-integration-plan.md` §0.1); `src/render/particles_gpu.cpp`
  only if the first compile surfaces latent errors (OE10 risk R8).
- **INI keys:** none new. The existing `SkyGfx/gpuParticlesEnable` gate is the switch
  (`skygfx.h:876`).
- **Acceptance:** full `python tools/fast_build.py` green; the ASI links; with the key
  0 every entry point no-ops and `skygfx_dbg.log` shows zero `[gpu_part]` device lines;
  with the key 1 (debug only) the caps probe logs vs/ps version and pool size; no new
  hook installed, no new draw call in a frame capture.
- **Legacy guarantee:** no config change, no hook change, no shader; a failed compile
  is caught by the build, not at runtime.
- **Effort:** S. **Depends on:** nothing.

### M1 - Effects config surface and menu (P0)

- **Goal:** the complete `[Effects]` key block, parse/clamp/save, ImGui rows, preset
  field, reset-registry defaults - all defaulting 0/off. No draw, no hook.
- **Files:** `src/skygfx.h` (append-only `Config` block after the backported block,
  `oe-merge-design.md` §6); `src/core/main.cpp` (parse near `:4445-4490`, save near
  `:5293-5305`); `src/core/debugmenu_ui.cpp` (new `G("Effects", ...)` group beside
  `G("Shields", ...)`, reset registry); `src/core/presets.cpp` (one preset field).
- **INI keys (the full surface, section 4):** `fxMasterEnable`, `fxTier`,
  `fxFireEnable`, `fxSmokeEnable`, `fxGlowEnable`, `fxSpriteEnable`,
  `fxEmissionModel`, `fxSoftParticles`, `fxDepthFade`, `fxAtlasFrames`, `fxSortMode`,
  `fxFlipbookLayers`, `fxFlipbookRes`, `fxSolverEnable`, `fxSolverHz`, `fxPuffBudget`,
  `fxTurbulenceProfile`, `fxTurbulenceStrength`, `fxRaymarchEnable`,
  `fxRaymarchSteps`, `fxRaymarchScale`, `fxShadowStrength`, `fxMaxPool`,
  `fxPerfBudgetMs`.
- **Acceptance:** INI save -> load -> identical values and clamps; every default is
  0/off (except documented clamps); menu reset defaults match `readIniFile` exactly;
  with all keys absent an existing INI loads unchanged; no hook, shader or draw added.
- **Legacy guarantee:** append-only config, old INIs keep working, `legacyCompat`
  parsing untouched (`oe-merge-design.md` §7.3).
- **Effort:** S. **Depends on:** M0 (same build).

### M2 - T0 unified billboard draw (P1)

- **Goal:** the first real draw. One quad batch (FFP vertex pipe + `WakeParticlePS`)
  for pooled particles, drawn at the RenderEffects boundary inside a producer
  window, with full state capture/restore, blend selection and back-to-front sort
  for the translucent case.
- **Files:** `src/render/particles_gpu.cpp` (render body replacing the
  `:349-351` TODO), `src/render/particles_gpu.h` (append-only instance fields),
  `src/core/main.cpp` (call site in `RenderEffects_hook`, `:2296-2315`),
  `shaders/ps/WakeParticlePS.hlsl` (new), `resources/resource.h` +
  `resources/Resource.rc` (new ID in the free 278+ block), `tools/fast_build.py`
  (multi-entry row), `src/render/pipelinecommon.cpp` (`CreateShaders` handle +
  `makePS`), `src/render/statecontract.cpp/.h` only if the translucent-additive
  profile is added.
- **INI keys:** `fxMasterEnable=0`, `fxSpriteEnable=0`, `fxTier=0`,
  `fxSortMode=1`, `fxMaxPool=512`, plus per-material `fxFireEnable` / `fxSmokeEnable`
  / `fxGlowEnable` gates.
- **Acceptance:** master 0 -> no PS bind, no draw, no state write; master 1 ->
  pooled particles draw with the correct blend (`SP_AdditiveGlow` for fire/glow,
  `SP_Faded` for smoke) and no black quads inside the corona window; the
  three-layer state evidence after the draw matches before it (`[FxAlpha]` no drift);
  a bisect key (`fxSpriteEnable`) turns only the draw off; A/B screenshot pair recorded;
  shader NULL -> the path skips cleanly (no FFP fallback needed for a new effect).
- **Legacy guarantee:** vanilla `g_fx.Render` is never suppressed; our draw is an
  overlay; window close and the frame-boundary sweep are unchanged.
- **Effort:** M. **Depends on:** M0, M1.

### M3 - T0 emission model + soft particles (P1)

- **Goal:** the pool becomes a real emitter: rate accumulator with sub-frame carry,
  lifetime min/max, gravity, wind as acceleration, box bounds with bounce/kill,
  size/colour/opacity over life, and depth-faded sprites against the INTZ alias.
- **Files:** `src/render/particles_gpu.cpp/.h` (per `oe-particles.md` §2.1 S-rows and
  the §3 ranked list), `shaders/ps/WakeParticlePS.hlsl` (depth fade + atlas UV from
  `seed`), `src/core/main.cpp` (config only), `src/render/postfx.cpp` (read-only depth
  alias use; no hook change).
- **INI keys:** `fxEmissionModel=0`, `fxSoftParticles=0`, `fxDepthFade=1.0`,
  `fxAtlasFrames=1`, `fxPuffLifeMin=1.0`, `fxPuffLifeMax=2.5`, `fxGravity=0.0`,
  `fxWindScale=1.0`.
- **Acceptance:** emission `pending += rate*dt` produces `floor(pending)` spawns at
  fractional ages (same seed -> same sequence); life min/max respected; no heap
  after init; no NaN over a 10-minute soak; soft particles fail open (no depth fade,
  no crash) when the depth alias is missing or on device reset; layers of the depth
  hook are suspended/restored on every path, including SEH.
- **Legacy guarantee:** `fxEmissionModel=0` keeps the current per-tick budget of 3
  (`particles_gpu.cpp:232-239`); `fxSoftParticles=0` keeps opaque sprites.
- **Effort:** M. **Depends on:** M2.

### M4 - Texture harvest and atlas (P1/P2)

- **Goal:** borrow fire/smoke/glow textures read-only from the game TXDs
  (`effectsPC.txd`, `particle.txd`) plus one shared flipbook atlas, never destroyed.
- **Files:** `src/render/particles_gpu.cpp` (harvest next to the `:10-12` note),
  a small `src/render/fx_textures.cpp` if the walk grows past one function; asset
  inventory from `oe-assets.md`.
- **INI keys:** `fxTextureSet=0` (0 = vanilla TXD only, 1 = harvested set),
  `fxAtlasFrames` (already in M1).
- **Acceptance:** missing TXD slot -> fail closed (untextured quad or skip, never crash);
  textures are borrowed and survive device reset; no file written to the game folder;
  texture memory delta recorded.
- **Legacy guarantee:** key 0 -> no harvest, vanilla textures only.
- **Effort:** S-M. **Depends on:** M2.

### M5 - T1 layered flipbook smoke (P2)

- **Goal:** N camera-facing slices per puff, half-res accumulate RT, one composite
  before `DrawPipeChain`; erosion via `NoiseCloudDensity` / `NoiseDither`.
- **Files:** `shaders/ps/FxSmokePS.hlsl` (new), `src/render/particles_gpu.cpp` (slice
  generation), `src/render/postfx.cpp` (composite insertion before `DrawPipeChain`,
  `:8007`; RT device-reset registration), `resources/resource.h/.rc`,
  `tools/fast_build.py`, `src/render/pipelinecommon.cpp`, config/menu files.
- **INI keys:** `fxSmokeLayers=3` (clamp 1..6), `fxSmokeRes=1` (1 = half, 2 = quarter),
  `fxSmokeDepthFade=1`, `fxSmokeErosion=0.5`.
- **Acceptance:** `fxSmokeLayers=0` -> no smoke pass at all and T0 output unchanged;
  layers 1 matches the M3 soft-sprite output; back-to-front order correct; at most
  2 extra passes; frame cost measured at 1080p and recorded; RT released on device
  reset; no gradient-in-flow-control compile errors.
- **Legacy guarantee:** key 0 -> the pass is never recorded and the RT is never created.
- **Effort:** L. **Depends on:** M3, M4, and the M2 perf verdict.

### M6 - CPU puff solver feeding the sprites (P2)

- **Goal:** fixed-POD puff simulation (buoyancy, drag, wind, lifetime, size growth,
  optional vorticity and point force) that produces the instances M2/M5 draw.
- **Files:** `src/render/particles_gpu.cpp` (or a new `src/render/fx_solver.cpp`),
  `src/render/particles_gpu.h`, config/menu files.
- **INI keys:** `fxSolverEnable=0`, `fxSolverHz=30`, `fxPuffBudget=128`
  (clamped `GPUPART_MIN_POOL..GPUPART_MAX_POOL`), `fxVorticity=0.0`,
  `fxPointForce=0.0`.
- **Acceptance:** deterministic LCG (same seed -> same trajectory); no heap after init;
  dt clamped; no NaN in a 10-minute soak; solver cost recorded at the default budget;
  `fxSolverEnable=0` leaves the M5 path unchanged.
- **Legacy guarantee:** solver off -> sprites are exactly the M5 emitter output.
- **Effort:** L. **Depends on:** M5.

### M7 - Turbulence library (P2, shared by M5/M8)

- **Goal:** the OpenEmber profile set as shared HLSL plus a CPU mirror, selectable per
  effect.
- **Files:** `shaders/include/FxNoise.hlsl` (new), `src/render/utilitynoise.cpp`
  (CPU mirror beside the existing generators), `src/render/particles_gpu.cpp`
  (profile select), menu/config.
- **INI keys:** `fxTurbulenceProfile=0` (clamp 0..8), `fxTurbulenceStrength=1.0`.
- **Acceptance:** shader and CPU mirror agree within tolerance; ALU hashes only (no
  `frac(sin(...))` chains); per-profile instruction count recorded; profile 0 is
  defined as today's noise; switching is live.
- **Legacy guarantee:** profile 0, strength 0 -> no change to M5 output.
- **Effort:** M. **Depends on:** M5.

### M8 - T2 raymarched volume (P3, perf-gated)

- **Goal:** bounded-volume raymarch in the emitter AABB, half-res, fixed steps,
  density from `NoiseFbm3` minus Worley erosion, temperature -> blackbody,
  single-scatter lighting from the PBR direct lights + Forward+ point lights,
  depth occlusion, one composite.
- **Files:** `shaders/ps/FxVolumePS.hlsl` (new), `src/render/particles_gpu.cpp` or
  `src/render/fx_volume.cpp`, `src/render/postfx.cpp` (RT registration + composite),
  `resources/resource.h/.rc`, `tools/fast_build.py`, `pipelinecommon.cpp`,
  config/menu.
- **INI keys:** `fxRaymarchEnable=0`, `fxRaymarchSteps=16` (clamp 8..32),
  `fxRaymarchScale=2` (clamp 1..4), `fxShadowStrength=0.0`.
- **Acceptance:** hard perf gate - at 1080p on the target GPU the frame cost increase
  is <= `fxPerfBudgetMs` (default 2.0) with no drop below the project baseline;
  otherwise the milestone ships disabled and this report records the number; steps
  clamp respected; gradient rules respected; RT reset-safe; shadow march degrades to
  no shadow when no depth/light source is bound; one test emitter only.
- **Legacy guarantee:** key 0 -> the pass is never recorded and the volume RT is
  never created.
- **Effort:** L. **Depends on:** M6, M7, and the M5 perf verdict.

### M9 - Offline authoring and export (P3, optional)

- **Goal:** bake a small emitter graph into the fixed preset table (no runtime
  interpreter) and support flipbook/VDB import-export as offline tooling.
- **Files:** `tools/fx_bake.py` (or similar), `docs/` only; no runtime file.
- **INI keys:** none runtime; presets gain one field.
- **Acceptance:** a baked preset round-trips; no Rust/wgpu dependency; VDB/EXR code
  never links into the ASI.
- **Legacy guarantee:** runtime is untouched; deleting the tool changes nothing.
- **Effort:** M. **Depends on:** M5, M8.

Milestone summary: P0 = M0, M1; P1 = M2, M3, M4; P2 = M5, M6, M7; P3 = M8, M9.

## 4. INI surface (complete)

New `[Effects]` section; every key documented with its clamp and what it gates.
Existing `[SkyGfx]` keys stay where they are and keep their defaults.

```ini
[Effects]                       ; all default OFF -> vanilla behaviour
fxMasterEnable=0                ; master gate for the whole stack
fxTier=0                        ; max tier: 0 billboard, 1 flipbook, 2 volume
fxSpriteEnable=0                ; T0 draw only (bisect lever)
fxFireEnable=0                  ; per-material gates
fxSmokeEnable=0
fxGlowEnable=0
fxEmissionModel=0               ; 0 = legacy per-tick budget, 1 = rate accumulator
fxSoftParticles=0               ; depth-faded sprites
fxDepthFade=1.0                 ; soft-particle strength
fxAtlasFrames=1                 ; flipbook frames per puff, clamp 1..16
fxSortMode=1                    ; 0 none, 1 back-to-front (translucent only)
fxTextureSet=0                  ; 0 vanilla TXD only, 1 harvested set
fxPuffLifeMin=1.0
fxPuffLifeMax=2.5
fxGravity=0.0
fxWindScale=1.0
fxSmokeLayers=3                 ; clamp 1..6, 0 = off
fxSmokeRes=1                    ; 1 half, 2 quarter
fxSmokeErosion=0.5
fxSolverEnable=0
fxSolverHz=30
fxPuffBudget=128                ; clamp GPUPART_MIN_POOL..GPUPART_MAX_POOL
fxVorticity=0.0
fxPointForce=0.0
fxTurbulenceProfile=0           ; clamp 0..8
fxTurbulenceStrength=1.0
fxRaymarchEnable=0
fxRaymarchSteps=16              ; clamp 8..32
fxRaymarchScale=2               ; clamp 1..4
fxShadowStrength=0.0
fxMaxPool=512                   ; clamp to GPUPART_MAX_POOL
fxPerfBudgetMs=2.0
```

Rules: every visual effect has its own key, and no key turns on more than one effect;
`fxMasterEnable=0` makes the whole block a no-op regardless of other values; the
existing `[SkyGfx]` shields (`coronaBlendShield`, `spriteFlushShield`,
`effectsAlphaBlock` = 1) and `gpuParticlesEnable` (0) keep their current meaning and
defaults.

## 5. Lane-to-milestone map (existing outputs that feed this plan)

| Existing lane report | Feeds | What it contributes |
|---|---|---|
| `oe-our-fire.md` (OE6) | M0, M1 | Ground truth: no fire code of our own; shield inventory |
| `oe-integration-plan.md` (OE10) | M0, M1, M2, M5, M8 | Build-registration gap, milestone ladder, 20-lane split, risk register |
| `oe-merge-design.md` (OE7) | all | Unified owner, tiers, data model, toggle structure, legacy guarantee |
| `oe-inventory.md` (OE1) | M1, M2 | Feature feasibility tags vs SM3.0 |
| `oe-particles.md` (OE4) | M3, M6 | Puff-model feature map and ranked port list |
| `oe-solver.md` (OE2) | M6 | CPU vs SM3.0 solver split, 32^3 recommendation |
| `oe-turbulence.md` (OE5) | M7 | Profile-to-SM3.0 mapping and slot estimates |
| `oe-renderer.md` (OE3) | M8 | Volume raymarch terms, SM3.0 feasibility |
| `oe-fire-perf.md` (OE8) | M2, M5, M8 | T1/T2/T3 cost model, 15% frame rule |
| `oe-assets.md` (OE9) | M4 | TXD inventory, minimal texture sets per tier |
| `oe-asset-pipeline.md` (OE12) | M9 | Flipbook/VDB export paths, offline only |
| `rage-peds-vfx.md` (RGV8) | M2, M3, M8 | Premultiplied additive, soft-particle math, corona cone/z-bias, lit sprite |
| `cryengine-particles-vfx.md` (CE11) | M2, M5 | Blend enum resolved at draw, alpha-clip model, soft-add option |
| `ReVC Shader System Reference.md` | M2 | CSO-in-RCDATA convention, central `CreateShaders` (note: ReVC targets vs_2_0/ps_2_0; we stay SM3.0) |
| `coronaShield` / `spriteFlushShield` lanes (W1-P3/W1-P5) | M2, M3 | The producer window and capture/close contract the stack consumes |
| `deep-audit-postfx-passes.md` | M5, M8 | Composite insertion point and postfx state discipline |

## 6. Risk register (ranked)

| # | Risk | Why it bites | Mitigation |
|---|---|---|---|
| R1 | **State races in the effects phase** | RenderEffects/PostEffects is the last state writer of the frame; a leaked override PS or blend reaches the next frame's quads (`main.cpp:2166-2175`, `:2317-2337`) | Draw only inside the producer window; use `pipeDeviceStateSet`; capture/close on every path incl. SEH; verify `[FxAlpha]` no-drift after each draw; bisect key per effect |
| R2 | **SM3.0 slot/constant limits** | 512 slots is a floor; blackbody + noise + shadow taps exceed it fast; 224 ps constants, no dynamic indexing | Cap base PS <= 512; caps-gate heavy variants; LUT texture for ramps; one packed constant block; record FXC slot counts per milestone |
| R3 | **Fill rate / overdraw** | Additive fire and multi-layer smoke are bandwidth-bound at 1080p | Layer clamp, half/quarter-res smoke, perf gate per milestone, measure before shipping on |
| R4 | **Dead module surprise** | `particles_gpu.cpp` is not in the build; its first compile may surface latent errors | M0 is a standalone P0 with a green build before any feature depends on it |
| R5 | **Merge magnets** | `main.cpp`, `skygfx.h`, `debugmenu_ui.cpp`, `vcxproj` are touched by the current ImGui/30-lane programs | One writer per file per wave; contiguous config/menu blocks; never renumber resource IDs (use 278+) |
| R6 | **Depth alias lifetime** | The INTZ alias is refreshed on reset; soft particles and volume occlusion depend on it | Fail open when missing; reset test in M3/M8 acceptance |
| R7 | **Asset harvest** | TXD walk is unported (`particles_gpu.cpp:10-12`); textures must be borrowed, never destroyed | M4 owns it; fail closed on a missing slot; never write to the game folder |
| R8 | **Scope creep from OE offline features** | VDB/EXR export, node-graph editor, Rust/wgpu would violate the runtime budget | Explicit non-goals; M9 is offline-only; no new runtime dependency |
| R9 | **INI/menu default drift** | The reset registry must mirror `readIniFile` or resets lie | M1 acceptance audits the table; M9 re-audits |
| R10 | **Device reset/loss** | New RTs (smoke, volume) must be released before `Reset` | Register them in the existing `postfx.cpp` reset path; reset test in M5/M8 |
| R11 | **Licence hygiene** | OpenEmber is MIT; ported algorithms need attribution | MIT notice in every ported header; `CREDITS.md` update |
| R12 | **Missing RC9 input** | `revc-09-merge.md` is absent, so the merged design may drift from RC9's intent | This plan cites the OE design docs directly; reconcile section 2-4 when RC9 lands |

## 7. Parity matrix

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| FX-1 | GPU particle pool + batched sprite draw | none - stock VC `CEffects`, fixed-function sprites | none - CPU `CEffects`/`g_fx.Render`, fixed-function | inert POD ring pool, wake sampling, no draw, not in build (`particles_gpu.cpp:349-351`) | adopt - finish the draw path (M2) | M |
| FX-2 | Soft particles (depth-faded sprite alpha) | none | none - sprites have no depth fade | depth alias exists in postfx, no particle consumer | adopt - RAGE math, fail-open (M3) | M |
| FX-3 | Layered flipbook smoke | none | sheet-based billboards only | no smoke pass; shared `Noise.hlsl` + half-res RT pattern available | defer to P2 - needs the M2/M3 base (M5) | L |
| FX-4 | Raymarched fire/volume with lighting | none | none | no volume pass; Forward+ light list and depth alias exist | defer to P3 - hard perf gate (M8) | L |
| FX-5 | One owner for corona/particle/additive sprite state | none - stock librw state | `CCoronas` writes ONE/ONE into the rw cache; black-quad class exists | producer window + flush shield + effects sweep already own it (`coronaShield.h`, `spriteFlushShield.h`, `main.cpp:2182-2288`) | keep and build on - it is the stack's state backend | S |

## 8. Recommended first wave (P0)

**P0 = M0 + M1**, matching OE10's L01-L04:

1. Register `particles_gpu.cpp` in `build/skygfx.vcxproj` and get a green build (M0).
2. Land the full `[Effects]` config block: `skygfx.h`, `main.cpp` parse/save,
   `debugmenu_ui.cpp` rows + reset registry, `presets.cpp` (M1).

Why: nothing draws, so the wave is low-risk, and it unlocks every later milestone with
a stable key surface. Wave 2 = M2 + M4 (draw path + textures), after which M3 is a
shader/emitter-only lane. M5 onwards waits on the M2 perf verdict.
