# OpenEmber inventory (OE1 lane)

Reference notes on the OpenEmber volume tool, read for what could be reused in the
SkyGfx+ D3D9 / SM3.0 pipeline. Everything below is from the OpenEmber repo docs
(`ARCHITECTURE.md`, `guide.md`, `NODES.md`, `LOOK-SPEC.md`) plus
`crates/openember-render/src/pass.rs` and the render crate file list, fetched
2026-12-20 from `github.com/opencodepers/openember` (`main`). The docs are external
material, quoted as data. Where the docs are silent, the row says *inferred*.

Feasibility tags are relative to this project, not to OpenEmber:

- **SM3.0-feasible** - expressible as ps_3_0 / vs_3_0: ALU + texture sampling,
  bounded loops, no compute, atomics, writable textures or storage buffers.
- **CPU-feasible** - can run on the CPU in the game process / tooling (DLL, CLI).
- **not-feasible** - needs compute shaders, wgpu, storage buffers, heavy GPU
  readback or a platform API that D3D9 does not have.

---

## 1. Crate map

OpenEmber is a Cargo workspace with twelve crates.

| Crate | Role (from ARCHITECTURE.md) | Tag |
|---|---|---|
| `openember-core` | Frozen types (`Grid`, `SimParams`, `Volume`, `Solver`, `Exporter`), the CPU solver, command table, parameter table | CPU-feasible |
| `openember-graph` | Node graph document (nodes, typed links, one JSON file); compiles to frozen `SimParams` + emitter list | CPU-feasible |
| `openember-gpu` | wgpu device picker and `GpuSolver`; WGSL passes in `solver/*.wgsl` | not-feasible (compute/wgpu); the math is CPU- or fragment-feasible |
| `openember-render` | The volume raymarcher: `raymarch.wgsl`, `look.wgsl`, `shadow.wgsl`, `bloom.wgsl`, `tonemap.wgsl`, `sprites*.wgsl`, `accumulate.wgsl`, `blend.wgsl` | SM3.0-feasible (fragment), with step-budget caveats |
| `openember-io` | Writes OpenVDB, PNG flipbooks, scene JSON, EXR, GIF, MP4 | CPU-feasible |
| `openember-ui` | egui panel, owns `UiState` | CPU-feasible (logic); the egui/wgpu backend is not |
| `openember-app` | Joins window, solver and renderer | not-feasible as-is (wgpu window); a D3D9 host is CPU-feasible |
| `openember-cli` | Same work with no window | CPU-feasible |
| `openember-mcp` | Exposes the CLI as MCP tools over stdio | CPU-feasible |
| `openember-look` | The CPU reference look | CPU-feasible; its math is SM3.0-feasible |
| `openember-library` | Presets and settings | CPU-feasible |
| `openember-mesh` | Mesh loading helpers (OBJ reader) | CPU-feasible |

Data flow: scene JSON -> app / CLI / MCP -> `openember-core` -> CPU solver or
`openember-gpu` -> density + temperature -> `openember-render` -> window or PNG ->
`openember-io`.

## 2. Solver overview

- Takes a scene's `SimParams` and a `Grid`, steps **density**, **temperature** and
  **velocity**. The CPU path in `openember-core` is the reference (threaded); the
  GPU path in `openember-gpu` runs the same order as compute passes and keeps
  fields on the device.
- `step_device` writes current density and temperature into two `R32Float` 3D
  textures, so the renderer needs no host copy.
- The CFL count is a device speed reduction plus a 4-byte readback. The app picks
  the substep count per frame from max speed; substeps 1-8 (ceiling), and 8
  pressure iterations are used in the 256^3 benchmark.
- Grid tiers: 32, 48, 64, 96, 128 cells (Quality: Low 48 / Medium 64 / High 96 /
  Ultra 128, 1 / 2 / 2 / 4 substeps). Render tiers: 128^3 live viewport, 256^3
  default still/headless, 512^3 / 768^3 when memory allows.
- Fields: density, temperature, velocity (3), pressure (last projection solve),
  fuel. Sources: Emitter / Particle Emitter / Burst inject fuel + temperature from
  a linked Shape. Forces: wind, vortex, drag, turbulence, line, toroidal, point,
  vector field, vorticles. Colliders: box, sphere, plane, cylinder, mesh. Mask cuts
  density / heat / both / velocity inside a sphere or box with a soft edge.
- Performance is measured on software devices (lavapipe / llvmpipe); no hardware
  GPU was measured, so the 8 ms hardware frame gate is open. Treat numbers as
  relative costs.

| Solver stage | Where it runs | Tag |
|---|---|---|
| Advect density / temperature / velocity | WGSL compute (GPU) or threaded CPU | CPU-feasible; SM3.0 only as fragment ping-pong, partial |
| Forces (buoyancy, vorticity, turbulence, wind, drag, ...) | per-cell compute / CPU | SM3.0-feasible as a per-cell fragment pass |
| Pressure projection (Jacobi iterations, 8) | compute / CPU | SM3.0-feasible only as MRT ping-pong; costly at 128^3 |
| CFL speed reduction + readback | device reduction + 4-byte readback | not-feasible on SM3.0; approximate on CPU |
| Emitter / mask / collider injection | compute or CPU | SM3.0-feasible (per-cell) / CPU |
| Particle simulation | GPU or CPU | CPU-feasible; not-feasible as compute |
| VDB / texture handoff | device -> `R32Float` 3D textures | SM3.0-feasible (sample a 3D texture) |

## 3. Renderer pass list

`Pass` in `pass.rs` is "one march, nine possible outputs" (the enum now has
eleven). Each is a raymarch output selected by a shader id.

| Pass | id | What it writes | Tag |
|---|---|---|---|
| Beauty | 0 | Graded look: smoke, fire, lights, background; tonemapped, display-referred | SM3.0-feasible (fragment); full-quality march needs a step budget |
| Density | 1 | Smoke density as greyscale | SM3.0-feasible |
| Temperature | 2 | Temperature through the fire ramp | SM3.0-feasible |
| Velocity | 3 | Flow direction as RGB, or speed through the ramp | SM3.0-feasible |
| Pressure | 4 | Pressure field of the last projection solve, grey with warm/cool sign tint (not divergence; a swirl shows a dipole) | SM3.0-feasible (needs the pressure texture) |
| Matte | 5 | White coverage on a transparent background | SM3.0-feasible |
| Depth | 6 | Distance to the first smoke sample, transparent background | SM3.0-feasible |
| Isosurface | 7 | Smoke surface at a density threshold, shaded from the density gradient | SM3.0-feasible (6 gradient taps) |
| Shaded | 8 | Graded look with a stronger light term, for shape over glow | SM3.0-feasible |
| Six Point | 9 | Volume lit from six directions around each sample | SM3.0-feasible (6 light taps, constant budget) |
| Fuel | 10 | Solver fuel field through the Fuel tab range and colour | SM3.0-feasible |
| Ground shadow | - | *Not a `Pass` variant.* The Ground node's contact shadow / floor look under the box, drawn in the beauty stage | SM3.0-feasible (short march or projected shadow) |

Supporting render stages (from the crate file list and LOOK-SPEC):

| Stage | Detail | Tag |
|---|---|---|
| Raymarch | `raymarch.wgsl`, blue-noise jitter, half-float target | SM3.0-feasible |
| Accumulation | While paused; 8 samples default headless (1-1024) | SM3.0-feasible (MRT ping-pong); sample count is time, not feasibility |
| Edge-aware filter | 5-tap filter on the HDR result | SM3.0-feasible |
| Bloom | `bloom.wgsl`, strength 0-0.4, threshold 1.0-1.5 | SM3.0-feasible |
| Tone map | `tonemap.wgsl`, exposure, filmic curve | SM3.0-feasible |
| Look | 372-float look block: studio stage, soot material, rim, shear, 4D detail. Blackbody `300 + T*760` K capped at 1950 K; luminance-preserving shoulder above a 1.2 peak; rim phase `0.25 + 0.75*dot^2`, 10-step rim march, blue-biased rim colour, gain 29 | SM3.0-feasible; the multi-step rim / multiple scattering are instruction-heavy |
| Sprites | `sprites.wgsl`, `sprites_depth.wgsl` for particle puffs | SM3.0-feasible (point sprites) |

Camera look contract (LOOK-SPEC): `camera_on = true`, non-zero target and radius,
3/4 low yaw/pitch, vertical FOV 23-28 degrees (~40-50 mm on a 36 mm sensor at
16:9), saved camera shared by the CLI render farm and the viewport.

## 4. Node families

45 node kinds, one example each in `assets/examples/nodes/` (`NODES.md`).

| Family | Nodes | Count | Tag |
|---|---|---|---|
| Solver | Simulation, Emitter, Particle Emitter, Burst, Force, Collider, Cylinder Collider, Volume Mask | 8 | CPU (graph) + SM3.0 for the per-cell math |
| Shape | Shape, Shape: Transform, Shape: Blend, Shape: Modifier, Shape: Noise | 5 | CPU-feasible (SDF-style math is also fragment-friendly) |
| Modulation | Modulator, Modulator: Constant, Cycle, Combine, ADSR, Oscillator | 6 | CPU-feasible |
| Colour | Colour Ramp, Gradient Map, Colour Adjust, Color, Color: Selector | 5 | CPU-feasible; ramp lookups are SM3.0-feasible |
| Scene / light / camera | Point Light, Spot Light, Directional Light, Ambient, Camera, Camera: Look At, Tone Curve, Skybox, Ground, Volume Shade | 10 | CPU + SM3.0 for the lighting math |
| Volume ops | Blur, Remap, Transform, Blend | 4 | CPU-feasible on the fields; SM3.0-feasible as post passes |
| Import | Import, Mesh Import, VDB Import, Camera Import, MIDI Import | 5 | CPU-feasible |
| Export | Export: Particles | 1 | CPU-feasible |
| Render | Render (ramp, emission, exposure, bloom, lights, pass, output) | 1 | SM3.0-feasible (fragment) |

## 5. Export paths

All exports run without a window. Flags win over environment variables, which win
over defaults; both end in the same exporter, so files and manifest match.

| Path | Files | Tag |
|---|---|---|
| `--export vdb` / `OPENEMBER_EXPORT_RUN=vdb` | OpenVDB `density` + `temperature`, 32-bit float, `Tree_float_5_4_3`, no compression, up to 128^3, uncompressed at scene resolution | CPU-feasible |
| `--export sequence` / `png` | One 8-bit sRGB PNG per frame with alpha, tone-mapped | CPU-feasible |
| `--export exr` | One 32-bit float linear-HDR EXR per frame (radiance from the half-float target, exposure, no tone curve; e.g. peak 43.36, mean 1.25 for `jet_engine`) | CPU-feasible |
| `--export exr-layers` | One EXR per frame with five layers: beauty, density, temperature, velocity, pressure | CPU-feasible (the layers themselves are SM3.0-renderable) |
| `--export flipbook` | PNG atlas (`columns x rows`) + JSON sidecar (frame size, count, atlas, range, pass) + `manifest.json` | CPU-feasible |
| `--export gif` | Looping GIF, 256 colours, median-cut palette, no dithering, + sidecar + manifest | CPU-feasible |
| `--export mp4` | H.264 through `ffmpeg -f rawvideo -pix_fmt rgba -c:v libx264 -pix_fmt yuv420p`; fails with a clear message if ffmpeg is missing | CPU-feasible |
| Scene JSON | Version 1: simulation fields, render look, preset name | CPU-feasible |
| Particles | JSON or CSV frames | CPU-feasible |
| Render farm | Sequencer JSON (frames, resolution, camera keys, output names) or job JSON -> PNG / EXR / VDB frames; shards and determinism in `RENDER-FARM.md` | CPU-feasible |
| Manifest | Name, range, step, size, pass, quality, fps, format, pattern, columns, rows, frame count, cancel flag; per-file path, frame, bytes, FNV-1a 64 checksum | CPU-feasible |

Export passes: Beauty (window / PNG), Shaded, Density, Temperature, Velocity,
Pressure, Matte, Depth, Isosurface. `--fit subject` refits the camera per frame so
the smoke/heat fills ~70 % of the frame.

## 6. GPU-compute-bound vs plain fragment/shader math

**GPU-compute-bound** (needs compute / storage access in OpenEmber):

- Solver field updates: advection, forces, projection, sanitize, mask, emitter,
  collider marking, CFL reduction.
- Particle simulation and any field post-op done on the device (blur, remap,
  transform, blend) when routed through `GpuSolver`.
- Volume field -> texture handoff (`step_device`).

**Plain fragment / shader math** (ALU + sampling, bounded loops):

- The raymarch: density/temperature integration, fire ramp, velocity colour,
  pressure tint, depth/matte, isosurface gradient.
- The look: blackbody, emission shoulder, rim march, six-point lighting, ground
  shadow, soot material, shear, 4D detail noise.
- Bloom, tonemap, 5-tap edge-aware filter, accumulation, blue-noise jitter,
  sprite blending.

**CPU / host work** (not shader math): graph compile, parameter/keyframe
evaluation, modulator curves, OBJ/VDB/MIDI/camera parsing, export encoders
(PNG/EXR/VDB/GIF/MP4), CLI/MCP/UI, scene and project IO.

## 7. Top 10 portable parts

Ranked by fit for a D3D9/SM3.0 pipeline (effort vs payoff).

| # | Part | Why | Tag |
|---|---|---|---|
| 1 | Volume raymarch fragment core (`raymarch.wgsl`) | Pure ALU + 3D texture sampling; the heart of any volumetric effect | SM3.0-feasible |
| 2 | Data pass outputs (density, temperature, velocity, pressure, fuel) | Cheap extra outputs from the same march; useful debug / AOV-style post effects | SM3.0-feasible |
| 3 | Isosurface gradient shading | 6 taps + shade; gives a surface look from a volume | SM3.0-feasible |
| 4 | Six-point lighting | 6 fixed light directions, fits the SM3.0 constant budget (we already run 7 lights in PBR) | SM3.0-feasible |
| 5 | Ground shadow / contact shadow | Short march or projected shadow under the box; high visual payoff | SM3.0-feasible |
| 6 | Bloom + tonemap + 5-tap edge-aware filter | Standard post chain, all fragment math | SM3.0-feasible |
| 7 | Blue-noise jitter + temporal accumulation | Turns a noisy low-step march into a clean frame via ping-pong MRT | SM3.0-feasible |
| 8 | Sprite particle rendering (`sprites.wgsl`) | Point sprite puffs blended into the volume | SM3.0-feasible |
| 9 | Pressure-field visualisation | The projection pressure texture with a warm/cool sign tint; a good debug view for a CPU solver | SM3.0-feasible (CPU-fed) |
| 10 | Graph compile + parameter/keyframe table (`openember-graph`, `openember-core`) | A JSON node graph -> flat `SimParams`; clean model for tooling | CPU-feasible |

Near misses, worth naming: the GPU solver itself is compute-bound and does not
port to SM3.0 (the CPU solver does); VDB/EXR/GIF/MP4 export is CPU-only; the
wgpu window app is tied to DX12/Vulkan/Metal.

## 8. Gaps and caveats

- No hardware GPU was measured; all GPU timing is software Vulkan (lavapipe) or
  llvmpipe. The 8 ms hardware frame gate is open.
- No exported VDB has been opened in Blender or Houdini.
- EXR is one RGBA colour layer: no named AOVs, no deep samples, only exposure.
- The MCP server is local stdio only; no HTTP, auth or multi-client.
- The render farm skips separate Scene nodes, particle sprites and a non-default
  camera FOV; its CPU fallback is capped at 32^3 and skips graph Force nodes.
- SM3.0 caveat for every "feasible" row: ps_3_0 has a finite instruction budget and
  no writable textures, so a full-quality OpenEmber march (shadow march, rim
  march, multiple scattering, 8+ samples) must be split across passes / MRT
  ping-pong and reduced in step count.
