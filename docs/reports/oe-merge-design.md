# OE-merge design: one unified effects stack for SA

Lane: OE7 (read-only design). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Inputs: OpenEmber README facts (Rust/wgpu volumetric fire+smoke, node-graph
solver, 11 render passes, presets, flipbook/VDB export, MIT); our stack
(`Noise.hlsl`, `particles_gpu.cpp`, `coronaShield`/`spriteFlushShield`
windows, the `postfx.cpp` chain). No `docs/reports/oe-*.md` existed at write
time, so OpenEmber facts below are taken from the README summary in the
dispatch, not from a source report.

Status: proposal only. Nothing in this document is implemented.

---

## 1. Problem and goal

SA's effects are three unrelated producers that all land in the same
sprite batch and race the same render state:

- **GTA fire/smoke/particles** - `g_fx.Render`, drawn inside `RenderEffects`
  (`src/core/main.cpp:2286-2289`).
- **Coronas and point-light glows** - `CCoronas::Render` (0x6FAEC0) and
  `CPointLights::Render` (0x7002D0), windowed by `coronaShield`
  (`src/render/coronaShield.h:13-33`).
- **Our added sprite work** - the GPU wake-particle pool
  (`src/render/particles_gpu.cpp`) and the water-splash `AddParticle`
  intercept (`src/render/neoWaterdrops.cpp:275`).

They already share one correctness problem: an additive glow producer writes
`ONE/ONE` into the rw cache while the device sits on some other block, so the
sprite's RGB=0 surround lands unmodulated as a black quad
(`src/core/main.cpp:2141-2164`). The current answer is a set of shields,
not a single owner: `effectsForceAlphaBlock`
(`src/core/main.cpp:2179-2207`), the producer window
(`src/render/coronaShield.h:13-33`), and the flush capture/close
(`src/render/spriteFlushShield.h:110-138`).

**Goal:** one effects stack with one owner and one data model, where the
existing sprite producers become tier-0 emitters, our effects become
first-class emitters, and OpenEmber-inspired upgrades are opt-in higher
tiers. The existing shields become the stack's state backend instead of
competing owners.

**Non-goals:** replacing `effectsPC.txd` art; rewriting `g_fx.Render`; a
runtime node-graph interpreter (SM3.0 has no dynamic loops -
`shaders/include/Noise.hlsl:30-35`); any change to the legacy INI surface.

---

## 2. Effect data model

All structures are POD, fixed-capacity, zero-initialised - the doctrine the
existing pool already follows (`src/render/particles_gpu.cpp:42-43`,
`src/render/spriteFlushShield.h:36-38`). No heap in the per-frame path.

### 2.1 Emitter

One emitter = one logical source (a burning car, a chimney, a muzzle flash,
a corona cluster). Fields:

| Field | Meaning |
|---|---|
| `pos`, `rot`, `scale` | world transform, re-read each tick |
| `shape` | point / sphere / box / cone / line + extents |
| `rate`, `budget` | spawns/sec; clamped by the shared per-tick budget (pattern: `src/render/particles_gpu.cpp:232-239`) |
| `material` | fire / smoke / dust / spark / steam / glow |
| `tierHint` | max tier this emitter may use (T0/T1/T2) |
| `life`, `size0`, `size1` | lifetime and size-over-life endpoints |
| `velBase`, `windScale` | launch velocity and wind coupling (wind source: `src/render/particles_gpu.cpp:241-257`) |
| `colourRamp` | index into a shared ramp table |
| `volumeParams` | T2 only: density scale, coverage, erosion, extinction, temperature |

Emitters are a fixed array (target 64) owned by the stack, addressed by
index. No pointers between emitters and puffs.

### 2.2 Puff

A puff is one billboard/slice instance - the existing
`GpuParticleInst` (`src/render/particles_gpu.h:47-57`) extended
append-only:

```
GpuParticleInst (existing, keep order)
  + rotation, atlasFrame      // flipbook (T1)
  + density, temperature      // raymarch seed (T2)
  + emitterIndex              // back-reference, no pointer
```

The ring pool stays the storage: `GPUPART_MAX_POOL` is 1024 with a
device-caps clamp (`src/render/particles_gpu.h:37-39`,
`src/render/particles_gpu.cpp:113-125`). Oldest-first overwrite is unchanged
(`src/render/particles_gpu.cpp:95-107`).

### 2.3 Volume

T2 only. One volume per emitter, described by an AABB/frustum plus the
`volumeParams` above. It owns no texture; it samples the shared packed
noise tile `s9` (`shaders/include/Noise.hlsl:8-19`) and the existing depth
alias (`g_ssaoDepthTex`, used at `src/render/postfx.cpp:8028`). Volumes are
rendered at reduced resolution into one shared scratch RT, never one RT per
emitter.

---

## 3. Render path per tier

### T0 - billboard (merge tier)

- One quad batch, FFP vertex pipe + custom PS, exactly the shape planned in
  `src/render/particles_gpu.h:13-16`.
- Source textures: harvested read-only from `effectsPC.txd` and never
  destroyed (`src/render/particles_gpu.cpp:10-12`, `:196-198`).
- State: our draw opens its own producer window (same contract as
  `CCoronas::Render`, `src/render/coronaShield.h:15-21`) so
  `effectsForceAlphaBlock` defers to us instead of fighting us
  (`src/core/main.cpp:2188-2207`), then writes state through
  `pipeDeviceStateSet` (declared via `coronaShield.h`, used at
  `src/render/particles_gpu.cpp:20-21`).
- Blend: premultiplied additive for fire/glow, alpha-test alpha for smoke -
  the same authored block the corona shield already installs
  (`src/render/coronaShield.h:56-64`).
- This tier is where the *existing* producers are folded in: GTA fire/smoke
  sprites, corona glows and our pool all become T0 emitters. Visually it can
  be identical to vanilla; the win is one owner and one state contract.

### T1 - layered flipbook

- Each puff becomes N camera-facing slices (N = 2..6) offset along the
  view ray, each sampling a frame of an atlas with a per-slice UV offset
  from `seed` (deterministic - the existing LCG, `src/render/particles_gpu.cpp:58-71`).
- Erosion/breakup uses the shared noise API: `NoiseCloudDensity`
  (`shaders/include/Noise.hlsl:130-137`) and `NoiseDither`
  (`shaders/include/Noise.hlsl:144-149`) so it degrades cleanly when the
  tile is absent (`NoiseTileOK`, `shaders/include/Noise.hlsl:234-239`).
- Soft intersection: sample the INTZ depth alias and fade by depth delta.
  This must run with the depth hook suspended/restored using the existing
  doctrine (`src/render/postfx.cpp:8124-8249`).
- Composite: accumulate slices into a half/quarter-res RT, then one
  full-screen composite. Target: at most 2 extra passes.

### T2 - raymarched volume

- Bounded-volume raymarch in the emitter AABB, half-res, fixed step count
  (no dynamic loop bound - SM3.0 rule, `shaders/include/Noise.hlsl:34`).
- Density: `NoiseFbm3` (`shaders/include/Noise.hlsl:116-123`) minus Worley
  erosion (`NoiseCloudDensity`), jittered by `NoiseBlue`/`NoiseDither`.
- Lighting: single-scatter approximation. Direct light colours come from the
  same upload set the PBR shaders use (VS `c5-c18`, PS `c5-c18`, per the
  register table in `AGENTS.md`); point lights come from the Forward+ light
  list (`src/render/forwardplus.cpp:244`, cap noted at `:44`); ambient from
  the timecycle path (`src/core/weather.cpp:408-442`).
- Temperature -> colour through a blackbody ramp; extinction from
  `volumeParams`.
- Occlusion/clip against scene depth; result composited once. Target: 1
  raymarch pass + 1 composite.

OpenEmber's 11-pass pipeline is a source of ideas, not a budget: on D3D9
SM3.0 we cap the whole stack at +4 passes over vanilla, and each tier is
independently switchable off.

---

## 4. Where it hooks the game

All addresses are GTA SA v1.0 US, matching the existing table
(`AGENTS.md` "Hooks"; `src/core/main.cpp:5871-5917`).

| Site | Address | Use |
|---|---|---|
| `RenderEffects` call | 0x53EAD3 | stack frame boundary: enter/exit already intercepted (`src/core/main.cpp:2286-2311`, installed `:5888`) |
| `CCoronas::Render` | 0x6FAEC0 | producer window open (`src/render/coronaShield.h:15`) |
| `CPointLights::Render` | 0x7002D0 | producer window open (`src/render/coronaShield.h:16`) |
| buffered-sprite flush draws | 0x70CF62 / 0x70CF9B | flush capture/close (`src/render/spriteFlushShield.h:140-146`) |
| post-fx TempBuffer draw | 0x701FE9 | last sprite flush of the effects phase (`src/render/spriteFlushShield.h:16-18`) |
| `AddParticle` (water) | 0x7294A6 | precedent for a particle call-site intercept (`src/render/neoWaterdrops.cpp:275`) |
| `CPostEffects::Render` | 0x7046E0 | postfx exit sweep (`src/core/main.cpp:2313-2333`, installed `:5895`) |
| `ColourFilter_switch` | 0x704D1E | postfx chain entry (`src/core/main.cpp:5907`) |

Phasing rule: the stack's first draw hook is the **RenderEffects boundary**
already owned by the mod - no new code patch is needed to start. A dedicated
`g_fx.Render` intercept (fire/smoke spawn source) comes later and follows the
0x7294A6 `MakeCALL` precedent.

T1/T2 composites go into the postfx chain before the PipeChain consumer
(`DrawPipeChain`, `src/render/postfx.cpp:8007`), because that pass reads the
front buffer and the depth/normal pack (`:8050-8072`, `:8182-8234`). Putting
the volume composite before it means reflections and lighting see the
effects instead of the effects being pasted on top.

---

## 5. Blending with reflections and lighting

- **Producer-window contract first.** Any draw of ours that is additive
  opens a window so `effectsForceAlphaBlock` defers
  (`src/core/main.cpp:2188-2207`, contract `src/render/coronaShield.h:13-33`).
  The frame-boundary safety close already exists
  (`CoronaWindow_Close`, `src/core/main.cpp:2296-2305`).
- **Reflections.** The PipeChain reflection uses the classify pack on `s4`
  in pass 3 (`src/render/postfx.cpp:8199-8228`). Emissive fire should be in
  the front buffer when that pass runs so it reflects; smoke should not be
  classified as reflective. This is a per-material classify bit, not a new
  pass.
- **Lighting.** T0/T1 modulate by timecycle + `CCoronas::LightsMult`, the
  same product the corona and character paths already read
  (`src/core/weather.cpp:408-442`, `src/entities/chars.cpp:51-97`). T2 adds
  the Forward+ direct lights (`src/render/forwardplus.cpp:244`) and the
  ambient term.
- **Depth.** Soft particles always sample the INTZ alias with the depth
  hook suspended and restored on every path, including the SEH path
  (`src/render/postfx.cpp:8124-8249`).
- **No new state owner.** The stack never writes raw device state without
  going through the capture/close or `pipeDeviceStateSet`
  (`src/render/spriteFlushShield.h:24-42`).

---

## 6. Toggle structure

Three layers, all defaulting OFF so the feature ships inert - the same rule
`gpuParticlesEnable` follows (`src/render/particles_gpu.cpp:167-181`,
`src/skygfx.h:876`).

```
[Effects]                       ; new section, all default 0
fxMasterEnable=0                ; master
fxTier=0                        ; max tier: 0 billboard, 1 flipbook, 2 volume
fxFireEnable=0                  ; per material
fxSmokeEnable=0
fxGlowEnable=0
fxFlipbookLayers=3              ; T1 knob, clamped 1..6
fxRaymarchSteps=16              ; T2 knob, clamped 8..32
fxRaymarchScale=2               ; T2 res divisor, clamped 1..4
fxMaxPool=512                   ; clamped to GPUPART_MAX_POOL
```

- **Config fields**: append to `Config` after the existing backported block,
  which is explicitly append-only (`src/skygfx.h:804-811`, e.g. `:876`).
- **INI read**: follow the clamp pattern at `src/core/main.cpp:4445-4490`.
- **INI save**: follow `src/core/main.cpp:5293-5305`.
- **ImGui**: a new `G("Effects", ...)` group beside the existing
  `G("Shields", ...)` rows (`src/core/debugmenu_ui.cpp:1738-1760`), each row
  via `rWn` with a tooltip naming exactly what it gates (pattern
  `:1751-1754`).
- **Presets**: one field in the preset writer (`src/core/presets.cpp:279`).
- **Live re-read**: every entry point reads the config each call, so toggles
  apply next frame without restart (`src/render/particles_gpu.cpp:84-91`).

---

## 7. Legacy-compat guarantee

1. **Byte-identical when off.** All new keys default 0. With the master off,
   no shader is loaded, no hook is installed beyond the existing ones, no
   device state is touched - the stable-config rule already implemented at
   `src/render/particles_gpu.cpp:167-181`.
2. **Shields are kept, not replaced.** `spriteFlushShield`,
   `coronaBlendShield` and `effectsAlphaBlock` keep their current defaults
   (1) and semantics (`src/skygfx.h:848-850`,
   `src/core/debugmenu_ui.cpp:1743-1760`). The stack consumes them.
3. **Old INIs keep working.** Missing keys take defaults; `legacyCompat`
   parsing is untouched (`src/skygfx.h:802`).
4. **Game assets are read-only.** Borrowed `effectsPC.txd` textures are
   never destroyed (`src/render/particles_gpu.cpp:10-12`, `:196-198`).
5. **Device reset-safe.** Module-owned objects are released on reset like
   the existing postfx resources (`src/render/postfx.cpp:6001`) and the pool
   shutdown (`src/render/particles_gpu.cpp:194-211`).
6. **Vanilla fallback per tier.** Turning off T1/T2 leaves T0, and turning
   off T0 leaves the game's own producers untouched - the same doctrine as
   the corona intercepts (`src/core/main.cpp:5879-5881`).

---

## 8. Tier ranking (effort vs impact)

| Rank | Tier | Effort | Impact | Ratio | Why |
|---|---|---|---|---|---|
| 1 | T0 billboard merge | S-M | M | **best** | Reuses pool, window and shields that already exist; fixes the shared black-quad class; no new shader required to start |
| 2 | T1 layered flipbook | M-L | H | medium | One new PS + one half-res RT; reuses `Noise.hlsl` and the depth alias; the visible look jump |
| 3 | T2 raymarched volume | L-XL | H (ceiling) | worst | Fixed-step SM3.0 raymarch, lighting integration, half-res RT, biggest perf and correctness risk |

Ranked by effort/impact, T0 first. Ranked by raw visual impact, T2 first.
The plan below takes T0 first for that reason.

---

## 9. Plan (bounded, P0 first)

**P0 - config surface and menu (no rendering).**
Add the `[Effects]` fields (`src/skygfx.h` append block, per `:804-811`),
INI read/save (`src/core/main.cpp:4445-4490`, `:5293-5305`), ImGui rows
(`src/core/debugmenu_ui.cpp:1738-1760` pattern), preset field
(`src/core/presets.cpp:279`). Acceptance: round-trips the INI, all defaults
0, no hook or draw changes. Files: `src/skygfx.h`,
`src/core/main.cpp`, `src/core/debugmenu_ui.cpp`, `src/core/presets.cpp`.

**P1 - T0 unified billboard path.**
Extend `GpuParticleInst` append-only (`src/render/particles_gpu.h:47-57`),
implement the quad batch render with full state capture/restore, open a
producer window around it, and call it from the RenderEffects boundary
(`src/core/main.cpp:2286-2311`). Acceptance: with `fxMasterEnable=0`
nothing changes; with it on, fire/smoke/glow draw through one batch and the
existing shields still pass. Files: `src/render/particles_gpu.{h,cpp}`,
`src/core/main.cpp`.

**P2 - soft particles + single-frame atlas.**
Depth-fade against `g_ssaoDepthTex` with the depth-hook doctrine
(`src/render/postfx.cpp:8124-8249`); atlas UV from `seed`. Acceptance: no
depth feedback lock, no black quads under the corona window.

**P3 - T1 layered flipbook.**
N slices per puff, half-res accumulate RT, one composite before
`DrawPipeChain` (`src/render/postfx.cpp:8007`). Shader uses
`shaders/include/Noise.hlsl` (`:130-137`, `:144-149`). Acceptance: layers=1
matches P2 output; layers=0 falls back to T0.

**P4 - T2 raymarched volume.**
One test emitter, half-res, fixed steps, `NoiseFbm3`/`NoiseCloudDensity`,
Forward+ lights, depth occlusion, one composite. Acceptance: gated per
emitter, `fxRaymarchSteps` clamp respected, frame cost measured before it
ships on.

**P5 - OpenEmber-inspired authoring (optional).**
Offline bake of a small emitter graph into the fixed preset table (no
runtime interpreter), and flipbook/VDB import-export as an offline tool.
This is where the node-graph and export ideas land without touching the
SM3.0 runtime.

Each phase is independently switchable and independently revertible; no
phase changes the meaning of an existing INI key.

---

## 10. Risks

- **SM3.0 static limits** - no dynamic loops, no integer textures
  (`shaders/include/Noise.hlsl:30-35`); every tier must have a fixed bound.
- **State races** - the effects phase is the last state writer of the frame
  (`src/core/main.cpp:2313-2333`); a leaked override PS reaches the next
  frame's quads (`:2166-2171`). The stack must restore on every path,
  including SEH.
- **Perf** - T2 is per-pixel heavy on D3D9; ship it off and measure.
- **Depth alias lifetime** - the INTZ alias is refreshed on reset
  (`src/render/postfx.cpp:6048`); soft particles must fail open when it is
  missing.
- **Asset extraction** - `effectsPC.txd` harvest is still a BACKPORT-TODO
  (`src/render/particles_gpu.cpp:10-12`); T0 needs it before it can draw.
