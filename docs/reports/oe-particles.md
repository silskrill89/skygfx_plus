# OpenEmber particle model vs our stack (OE4)

OE4 lane. Date 2026-12-20. Read-only research; the only file written is this
report.

Sources:

- OE: `docs/PARTICLES.md` and the particle rows of `docs/NODES.md` from
  `raw.githubusercontent.com/opencodepers/openember/main/docs/` (fetched this
  session). Quoted inline below.
- Ours: `C:/Dev/shaisse_hub/skygfx_plus` as checked out this session.

OpenEmber is a volumetric smoke app: its puffs are simulated **and** injected
into the solver fields. Our tree has no fluid solver, so the solver-coupling
rows (Injection: Fuel/Temperature, puff-to-field writes) have no target here and
are marked N/A instead of ranked. Everything that is a sprite-side simulation
row or a sprite draw row does have a target.

---

## 1. The OpenEmber model

### 1.1 Puff simulation (`docs/PARTICLES.md`)

The Particle Emitter carries the ten EmberGen tabs: **Emission, Transform,
Freeze, Life, Initial forces, Active forces, Collisions, Shape, Rendering,
Injection**. Every numeric row has a keyframe diamond, a curve and a
reset/randomize menu.

| Group | Rows (units) | Model |
|---|---|---|
| Emission | Continuous emission (on/off), Burst emission (on/off), Burst size (puffs), Emission Rate (puffs/s), Jitter Distance (m), Spawn on surface (on/off), Emission style (Regular/Entangled/Clumped), Entanglement count (pairs), Clumped count (puffs), Clump size (m), Sub-frame emission (on/off), Seed (int) | Steady stream and/or one-shot burst at Burst time; live count = rate x life; jitter scatters births around the birth point; surface-only births sit on the shape edge; sub-frame sampling spreads the stream between frames for fast motion; one seed repeats the whole cloud. |
| Transform | Position XYZ (m from box centre), Rotation XYZ (deg), Scale (multiplier of spawn shape) | Places and orients the spawn shape. |
| Freeze / Life | Emit frozen particles, Lifetime limits / min limit (s), Timing randomness (0..1) | Frozen puffs hold at birth; a non-zero min gives a random life between min and max; timing randomness jitters birth spacing. |
| Initial forces | Initial speed Type (None/Axis/Cone/Range), Speed scale (m/s), Velocity XYZ (direction; length = axis speed), Min/Max speed (m/s), Cone spreading (deg, half-angle), Cone filling (0..1) | Birth velocity along an axis, inside a cone, or in a range; cone filling biases samples toward the cone centre. |
| Active forces | Velocity damping (s^-1), Gravity multiplier, Particles bounciness (0..1), Particles friction (0..1), Non ground bounds and Ground bound (Ignore/Stop/Bounce/Kill) | Per-puff drag and gravity, plus boundary response with restitution and tangential friction. |
| Force nodes | Wind (m/s^2; direction, box, falloff), Vortex (m/s^2; axis, radius m, pull -1..+1, box, falloff), Drag (s^-1; box, falloff), Turbulence (m/s^2; scale m, speed cycles/s, octaves, seed), Point (m/s^2; position, box, falloff linear/smooth/inverse square) | Forces are graph nodes linked to the Simulation and move puffs each step; each has a box and a falloff. "Point" is the attractor force. |
| Collisions | Colliders from the graph (box, sphere, plane, cylinder) with Bounce, Friction and Kill on contact; mesh collider surfaces are an open row in `docs/ROADMAP.md` | Puffs reflect/slide/die on solid shapes. |
| Shape | Spawn shape (Point/Box/Sphere/Mesh surface), Size XYZ / Radius (m), Position, Rotation, Size limits min/max (m), Roundness (0..1), Sharpness (0..1), Particles render type (camera aligned soft card / point dot), Size scale by life (four-point curve birth-to-death) | Spawn volume and the sprite silhouette/edge; the size curve is a four-point drag curve. |
| Rendering | Render particles, Emissive boost, Display scale multiplier, Opacity (0..1), Alpha attenuation over life, Color attenuation over life, Particles blend type (Additive/Translucent/Translucent additive), Color over life (sRGB stops) | Sprite brightness, size and fade; colour-over-life is a stop ramp. |
| Injection | Fuel, Temperature | How much each puff adds to the solver fields. **N/A here** (no solver). |

### 1.2 Sprite drawing (`docs/PARTICLES.md`, Rendering)

> "Sprites are soft round cards, sorted back to front, and drawn in the
> viewport and the beauty render pass. Additive uses One/One, Translucent uses
> SrcAlpha/OneMinusSrcAlpha and Translucent additive uses SrcAlpha/One."

So the draw model is: camera-facing soft round card, painter-sorted
back-to-front, three blend pairs, colour/opacity modulated per puff.

---

## 2. Feature map to our stack

Effort scale (house style, same as `rage-peds-vfx.md`): **S** <= half a day,
**M** = 1-3 days, **L** = needs new render targets/hooks.

### 2.1 Simulation

| OpenEmber feature | Ours today (anchor) | Rank | Target file |
|---|---|---|---|
| Continuous emission + rate (puffs/s) | Per-tick hard budget of 3 spawns shared by every wake segment (`particles_gpu.cpp:43`, `:232-239`), no rate accumulator, no live = rate x life | **S** | `src/render/particles_gpu.cpp` |
| Burst emission (time, size) | None; spawns only follow wake flushes (`:217-297`) | **S** | `src/render/particles_gpu.cpp` |
| Lifetime min/max + timing randomness | Random life 1.0-2.5 s at birth (`:288`), expire at `:333-337`; no min/max rows, no timing jitter | **S** | `src/render/particles_gpu.cpp` |
| Initial speed Axis / Cone / Range + cone spreading/filling | Fixed drift from wind and random jitter (`:243-286`); no cone, no speed range, no axis length | **M** | `src/render/particles_gpu.cpp` |
| Spawn shapes Point/Box/Sphere + surface-only + size limits | Random vertex on the Im3D wake span plus 0.6 m jitter and +0.05..0.15 z (`:262-282`); effectively a line/surface spawn | **M** (mesh surface **L**) | `src/render/particles_gpu.cpp` |
| Size over life (4-point curve) | `size` fixed at birth (`:289`), never read (no draw) | **S** (eval) | `src/render/particles_gpu.cpp` |
| Colour / opacity over life + attenuation | No colour field at all (`particles_gpu.h:47-57`); vertex alpha is folded into size at birth (`:276-289`) | **S** | `src/render/particles_gpu.cpp` |
| Sub-frame emission | None; the once-per-tick latch (`:308-312`) and the tick budget are the opposite (quantised births) | **S** (after the rate accumulator) | `src/render/particles_gpu.cpp` |
| Emission styles Entangled / Clumped + clump size | Independent random vertex per spawn (`:262-264`) | **L** (low payoff) | `src/render/particles_gpu.cpp` |
| Gravity (multiplier) | None; velocity only decays (`:323-325`) | **S** | `src/render/particles_gpu.cpp` |
| Drag / velocity damping | Exponential damping `1 - 0.5*dt` (`:323-325`) | **done** | `src/render/particles_gpu.cpp` |
| Wind force (direction, box, falloff) | Wind only sets birth drift (`:243-253`); no per-frame acceleration | **S** (force) / **M** (box+falloff) | `src/render/particles_gpu.cpp` |
| Vortex (axis, radius, pull) | None | **M** | `src/render/particles_gpu.cpp` |
| Turbulence (scale, speed, octaves, seed) | None; `GrassPosHash01`-style hash is the cheap precedent (`PC_GrassRenderer.cpp:130-139`) | **M** (octaves **M+**) | `src/render/particles_gpu.cpp` |
| Point / attractor (position, falloff modes) | None | **S** (inverse-square with clamp) | `src/render/particles_gpu.cpp` |
| Bounds Ignore/Stop/Bounce/Kill + bounciness/friction | None | **S** (box) | `src/render/particles_gpu.cpp` |
| Colliders box/sphere/plane/cylinder + Bounce/Friction/Kill | None; the capsule push in `PC_GrassRenderer.cpp:661-693` is the closest resolution pattern | **M** (mesh **L**) | `src/render/particles_gpu.cpp` |
| Freeze + Transform (position/rotation/scale) | None | **S** | `src/render/particles_gpu.cpp` |
| Injection Fuel/Temperature | No solver | **N/A** | - |

### 2.2 Sprite drawing

| OpenEmber feature | Ours today (anchor) | Rank | Target file |
|---|---|---|---|
| Quad batch draw path | No draw; phase 1 ends at `particles_gpu.cpp:349-351` (`BACKPORT-TODO`). `WakeParticlePS` is not in this tree (`docs/plans/merge-matrix-shaders-resources.md:138`) | **M** | `src/render/particles_gpu.cpp`, `shaders/ps/WakeParticlePS.hlsl`, `resources/Resource.rc` |
| Soft round sprite (roundness/sharpness) | No PS; the CSprite path is fixed-function (`main.cpp:1587-1690`) | **S** (once the PS exists) | `shaders/ps/WakeParticlePS.hlsl` |
| Back-to-front sort | No sort; pool is a ring in spawn order (`particles_gpu.h:95-107`) | **S** | `src/render/particles_gpu.cpp` |
| Additive blend (One/One) | Profile exists: `SP_AdditiveGlow` (`statecontract.cpp:147-152`) | **S** | `src/render/particles_gpu.cpp` (draw) via `pipeDeviceStateSet` (`pipelinecommon.cpp:1650`) |
| Translucent (SrcAlpha/OneMinusSrcAlpha) | Profile exists: `SP_Faded` (`statecontract.cpp:141-146`) | **S** | same |
| Translucent additive (SrcAlpha/One) | No profile row (`statecontract.h:31-47`, `:49-65`) | **S** | `src/render/statecontract.cpp` + `src/render/particles_gpu.cpp` |
| Camera-aligned vs point render type | No draw; billboard math absent | **M** | `src/render/particles_gpu.cpp` |
| Emissive boost / display scale / opacity rows | No draw; no per-instance colour (`particles_gpu.h:47-57`) | **S** | `src/render/particles_gpu.cpp` |

---

## 3. Ranked port list

Ordered by (visual payoff x confidence) / effort within each band.

### S - do first

1. **Sprite quad batch with soft round PS + blend select + back-to-front
   sort.** This is the gate for every other render row: without it size/colour
   over life and the blend modes are invisible. Reuse `SP_AdditiveGlow` /
   `SP_Faded` (`statecontract.cpp:141-152`) through `pipeDeviceStateSet`
   (`pipelinecommon.cpp:1650`), and sort only the translucent case (additive is
   order-independent). Target: `src/render/particles_gpu.cpp` +
   `shaders/ps/WakeParticlePS.hlsl` + `resources/Resource.rc`.
2. **Emission rate accumulator + sub-frame carry.** Replace the 3-per-tick
   budget (`:232-239`) with `pending += rate*dt`, spawn `floor(pending)` at
   fractional ages between ticks. Target: `src/render/particles_gpu.cpp`.
3. **Lifetime min/max and gravity.** A min/max row reuses the existing age/life
   expire; gravity is one `vel.z -= g*dt` before the integrate at `:339-344`.
   Target: `src/render/particles_gpu.cpp`.
4. **Size / colour / opacity over life evaluation** (four-point size curve,
   colour stops, alpha attenuation). Pure CPU eval stored per instance; pair it
   with port 1. Target: `src/render/particles_gpu.cpp`.
5. **Bounds box with Bounce/Kill + bounciness/friction.** Clamp, reflect the
   normal component by restitution, scale the tangential component by friction.
   Target: `src/render/particles_gpu.cpp`.
6. **Wind and Point/attractor forces.** Wind already has `CWeather__Wind` /
   `WindDir` at birth (`:243-253`); move it into the update as an acceleration.
   Point force is inverse-square with a clamp. Target:
   `src/render/particles_gpu.cpp`.

### M - next

7. **Birth velocity cone/range** (axis, half-angle, cone filling, min/max
   speed). Needs an orthonormal basis around the axis; the terrain-basis code
   in `PC_GrassRenderer.cpp:144-193` is the pattern.
8. **Spawn shapes Point/Box/Sphere + surface-only + size limits.** Mesh
   surface sampling stays L (needs a mesh sampler we do not have).
9. **Vortex + turbulence (+ force box/falloff).** Turbulence can reuse a
   position hash like `GrassPosHash01` (`PC_GrassRenderer.cpp:130-139`);
   octaves and a seeded field are the expensive part.
10. **Colliders box/sphere/plane/cylinder** with Bounce/Friction/Kill. The
    closest-point + push pattern is the player capsule in
    `PC_GrassRenderer.cpp:661-693`.
11. **Camera-aligned vs point billboard** and the remaining render rows
    (emissive boost, display scale, opacity).

### L - later

12. **Emission styles Entangled / Clumped** (clump grouping and clump radius):
    low payoff for a wake/spray emitter, high bookkeeping.
13. **Mesh-surface spawning and mesh colliders** (OpenEmber still lists mesh
    collider surfaces as a roadmap row). Needs mesh sampling infrastructure.
14. **Injection / solver coupling** - N/A; there is no volume solver here.

---

## 4. What SpringValue / Im3D already provides

**SpringValue: not present in this checkout.** There is no `SpringValue`
symbol in `src/` (or anywhere under `C:\Dev` as checked out this session), so
nothing is claimed as provided. If the OE4 lineage carries a spring value type
elsewhere, it is not backported here. A POD spring (`value`, `velocity`,
`stiffness`, `damping`, `Step(dt)`) is small and would be useful for smoothed
opacity/size fades, but it would be new code in `particles_gpu.cpp`.

**Im3D: present and load-bearing.** The game's immediate-mode batch is the
shared vertex path we already piggyback on:

- Buffer: world-space `RwIm3DVertex` array at `0xC4D958` (36-byte stride),
  counts at `0xC4B950`/`0xC4B954`, index list at `0xC4B958`
  (`main.cpp:89`, `mirrorPass.cpp:163-165`, `waterPipe.cpp:1370`).
- Wrappers: `RwIm3DTransform` / `RwIm3DEnd` / `RwIm3DRenderIndexedPrimitive`
  (`main.cpp:3133-3143`).
- Precedent for taking over a draw: the water pipe renders the same TempBuffer
  with its own VS/PS and `RwD3D9DrawIndexedPrimitiveUP` (`main.cpp:3154-3190`,
  `waterPipe.cpp`), and `mirrorPass.cpp` detects a trailing quad from the same
  buffer.

What Im3D gives the particle port: a ready world-space triangle source, a
fixed POD layout, and a proven pattern for a custom state + shader draw of that
batch. What it does **not** give: per-particle state, sprite textures, sorting,
blend profiles (that is `coronaShield`/`statecontract`) or time integration
(that is the `particles_gpu.cpp` pool).

Other scaffolding already in place:

- `particles_gpu.h/.cpp`: POD ring pool, LCG RNG, caps probe (VS/PS 3.0),
  config gate, age/life/expire, damping integrate, per-tick latch.
- `coronaShield` + `statecontract`: the sprite-state window, the `0x700B6B`
  CSprite wrapper extension (`coronaShield.cpp:665-681`), and the two blend
  profiles above.
- `PC_GrassRenderer.cpp`: the CPU-loop idioms this port should copy -
  squared-distance culling/LOD (`:197-232`), position-hash phase
  (`:130-139`), terrain basis (`:144-193`), capsule collision push
  (`:661-693`), wind shear + renormalise (`:723-753`), change-detected
  material uploads (`:435-580`).

---

## 5. Notes and limits

- OpenEmber's particle system is a graph node with Shape/Force/Mask/Modulator
  inputs (`NODES.md`, `particle_emitter.ember`); ours is an event-driven pool
  fed by wake geometry plus INI config. The port is therefore feature-by-feature
  into the pool, not a node-graph port.
- Additive blending is order-independent, so the back-to-front sort matters
  only when the translucent or translucent-additive mode is selected. Sorting
  <=1024 instances per frame is cheap.
- `GpuParticleInst` has no colour; adding one field is cheaper than a per-draw
  curve lookup, but the curve-eval port should keep the seed so the colour can
  also be evaluated at draw time.
- The `effectsPC.txd` harvest and the `WakeParticlePS.cso` resource are already
  listed as missing dependencies in `particles_gpu.cpp:9-22`; the render port
  must land them together with the shader entry and device-reset invalidation.
- The current wake spawn consumes wind at birth only; OpenEmber's Wind is a
  per-step acceleration. Moving it into the update changes wake look, so gate
  it behind the existing `gpuParticlesEnable` config path.
