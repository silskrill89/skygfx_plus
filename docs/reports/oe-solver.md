# OE2 - OpenEmber solver on GTA SA: CPU vs SM3.0 feasibility

Status: research report, 2026-12-20. Read-only survey; no code changed.

Sources:
- OpenEmber docs: [ARCHITECTURE.md](https://raw.githubusercontent.com/opencodepers/openember/main/docs/ARCHITECTURE.md), [PERFORMANCE.md](https://raw.githubusercontent.com/opencodepers/openember/main/docs/PERFORMANCE.md), [TURBULENCE.md](https://raw.githubusercontent.com/opencodepers/openember/main/docs/TURBULENCE.md), [guide.md](https://raw.githubusercontent.com/opencodepers/openember/main/docs/guide.md), [README.md](https://raw.githubusercontent.com/opencodepers/openember/main/README.md)
- OpenEmber source read at HEAD (`a9a8de0`): `crates/openember-core/src/cpu/mod.rs`, `cpu/advect.rs`, `cpu/forces.rs`, `cpu/subgrid.rs`, `params.rs`, `multigrid.rs`
- Local SM3.0 reference: [SM3.0 D3D9 Limits and Restrictions.md](../SM3.0%20D3D9%20Limits%20and%20Restrictions.md)

## 0. Bottom line

**CPU: yes for 32³, yes for 64³ only with threads and a lean projection, no for 128³ at 60 fps.**
**SM3.0: every solver stage can be expressed as multi-pass gather work (no stage is strictly impossible), but it is a partial path: 20-35 render passes per substep, 16-bit float render-target precision, and no cheap readback. The best SM3 use is rendering the volume, not simulating it.**

Recommended split for the ASI: simulate at 32³ (or 48³, or 64³ with half/quarter grids) on the CPU with a threaded red-black projection, and raymarch the resulting density/temperature volume in a ps_3_0 pass. The half/quarter field grids are the single best CPU budget lever.

## 1. What the OpenEmber solver actually does

From `crates/openember-core/src/cpu/mod.rs` (step order, verbatim):

> One substep runs: advect velocity, advect density, temperature and fuel, add forces (buoyancy, gravity, vorticity, turbulence), project the velocity, remove open-top outflow, combust, cool and damp, then apply boundaries. Solid walls are the x and z faces and the bottom. The top is open.

Key design facts:

- **Dense Eulerian grid**, x-fastest, `[f32; 3]` velocity and one `f32` each for density, temperature, fuel. All buffers are allocated once; `step` does not allocate.
- **Semi-Lagrangian advection** with trilinear interpolation; one backtrace is shared by all four fields (`cpu/advect.rs`: "Velocity, density, temperature and fuel share one backtrace per cell").
- **MacCormack** is an optional second-order correction: forward sample, rewind, reverse sample, then `first + 0.5 * (orig - second)` clamped to the min/max of the eight source texels. The clamp is what keeps slabs and coarse grids bounded.
- **Pressure projection**: Jacobi is the only smoother. The CPU uses red-black Jacobi; the GPU uses one plain Jacobi pass per sweep. The current 6c/6d solve is a recursive V-cycle down to 4³ with two pre- and two post-smooths per level (PERFORMANCE.md). At 128³ that is "4 full-res sweeps plus 20 coarse sweeps, instead of 20 full-res sweeps".
- **Vorticity confinement**: curl is computed once; the force is `(N x omega) * strength * cell * dt` with `N = normalize(grad |omega|)`. `vorticity` and `confinement` are two separate strengths applied in sequence, so the GPU fuses them into one pass.
- **Buoyancy**: `lift = buoyancy * (T - ambient) * dt` plus a hash-based ragged term, then gravity and wind are added in the same pass (`cpu/forces.rs`).
- **Cooling / damping**: `T = ambient + (T - ambient) * (1 - cooling*dt)`, density times `(1 - dissipation*dt)`, velocity times `(1 - damping*dt)`.
- **Combustion**: fuel above ignition burns at 3.0/s, releases 4.0 heat and 0.5 smoke per unit.
- **Turbulence**: a seeded, divergence-free curl-noise field built once per seed, plus a height-scaled twist/cross-shear. The TURBULENCE.md presets write `turbulence`, `vorticity_confinement`, `confinement`, `wind`, `velocity_damping`, `subgrid_strength`, `subgrid_scale`, noise scale, speed and octaves; the seed rule is `2654435769 XOR seed_offset`.
- **Sub-grid turbulence** (`cpu/subgrid.rs`) is *not* a resolution grid. It is one analytic divergence-free push, each component depending on the two axes it does not run along: "the field adds no divergence and the projection has almost nothing to remove".
- **Half/quarter grids** (`multigrid.rs`) are separate solvers: "An extra grid is a second solver at a coarser resolution... its cells are `divisor` times bigger and its step is `divisor` times longer". Roles: density, velocity, temperature, fuel, custom A, custom B; divisor 1-4; min axis 4. The main grid steps first, then extras finest to coarsest. Memory accounting is 6 f32 per cell over all grids.
- **Slabs** (GPU path only): every field is cut along z and every pass runs once per slab, with two halo planes. 108.7 bytes/cell on the device. This exists to fit large grids in a limited buffer, not because the algorithm needs it.

## 2. Cost basis and assumptions

Everything below is an estimate anchored on published numbers. Per-stage splits are inferred from the pass structure, not measured stage by stage.

**CPU basis.** OpenEmber's own single-thread CPU solver on a shared 4-vCPU Xeon E-2386G VM (PERFORMANCE.md, 1 substep, default 20 pressure iterations):

| Grid | Cells | Time | Per cell |
|---|---:|---:|---:|
| 32³ | 32,768 | 4.6-5.1 ms | ~140-155 ns |
| 64³ | 262,144 | 32.9-42.4 ms | ~125-160 ns |
| 128³ | 2,097,152 | 248-347 ms | ~118-165 ns |

Scaling to a current desktop (higher IPC/clock, ~2x per core, 4-8 worker threads, ~4x more) gives roughly **8x** the VM's throughput, i.e. ~15-20 ns/cell per substep. That factor is the main uncertainty; the report marks estimates that depend on it.

**GTA SA budget.** 60 fps is 16.7 ms. The game itself is CPU-bound and needs most of it; assume the simulation may spend **2-4 ms/frame** without dropping frames. That is the "60 fps" test used below.

**SM3 basis.** A volume pass writes one field (or one packed RGBA target) at a time, because the brief excludes MRT. With a 2D slice atlas, one pass covers the whole grid in one draw: 32³ = 32,768 pixels (256x128 atlas), 64³ = 262,144 pixels (512x512), 128³ = 2,097,152 (2048x1024). The GPU cost of a pass is small on modern hardware; the cost that matters in D3D9 is per-pass CPU overhead (SetRenderTarget + viewport + shader + texture + draw, ~5-10 us).

## 3. Per-stage verdicts

Verdict legend:
- **CPU-OK** - fits a ~2-4 ms/frame budget at 32³, and at 64³ where stated, on a modern multi-core desktop.
- **SM3-PARTIAL** - expressible in ps_3_0 as multi-pass gather work with the stated restrictions.
- **IMPOSSIBLE** - cannot be done under the constraints, or only with a stall that costs the frame.

| Stage | CPU verdict and cost (32³ / 64³) | SM3 verdict and cost | Why |
|---|---|---|---|
| Grid / slab model | **CPU-OK**. 6.3 MB at 64³ for the six fields; ~15-20 MB with scratch. Slabs unnecessary. | **SM3-PARTIAL**. 1 atlas per field; 1 MB per RGBA16F field at 64³. Direct 3D-texture write is **IMPOSSIBLE** in D3D9. | CPU memory is trivial; D3D9 volume textures are sample-only, so writes must go to 2D slices. |
| Advection (semi-Lagrangian) | **CPU-OK**. ~0.5-1 ms ST / 0.15-0.3 ms 4T at 32³; ~4-8 ms ST / 1-2 ms 8T at 64³. | **SM3-PARTIAL**. 2 passes per substep (velocity packed RGB, density+temperature+fuel packed RGB). ~8 fetches per field per texel, manual trilinear. | Pure gather, no scatter. Needs `tex2Dlod` + point filtering because of the atlas. |
| MacCormack | **CPU-OK (tight at 64³)**. 2-2.5x advection: ~2-5 ms 8T at 64³. | **SM3-PARTIAL**. 6 passes instead of 2; the clamp pass needs the 8 source texels again. | Two extra advections plus min/max clamp; all gather work. |
| Pressure projection (Jacobi) | **CPU-OK at 32³**. 20 sweeps ~1-1.5 ms ST / 0.3-0.5 ms 4T. At 64³ only with V-cycle or threads: ~0.5-1 ms 8T with multigrid; 20 plain sweeps is ~2-5 ms 8T. | **SM3-PARTIAL**. 22 passes at 20 sweeps (divergence + 20 Jacobi + gradient), 10-12 at 8-10 sweeps. 7 fetches per Jacobi texel. | Fits SM3, but it is the pass-count hog, and 16F pressure storage limits convergence. A multipass V-cycle has *more* passes than plain Jacobi at these sizes, so plain Jacobi is cheaper in D3D9. |
| Vorticity confinement | **CPU-OK**. Curl + magnitude + confinement: ~0.5-1 ms ST at 64³, ~0.2-0.4 ms 8T. | **SM3-PARTIAL**. 2 passes (curl packed with \|curl\| in A; confinement force). | Gather only; signed values need a float target. |
| Buoyancy / cooling | **CPU-OK**. <0.5 ms at 64³ threaded. | **SM3-PARTIAL**. 3-4 passes (buoyancy+gravity, cooling+dissipation, damping, combustion). | Branchless `min/max/step` works; the integer hash in ragged buoyancy must be replaced by a float hash or a noise texture (ps_3_0 has no bitwise ops). |
| Half / quarter sub-grids | **CPU-OK**. A half grid is 1/8 the cost, a quarter 1/64; interpolation between grids is cheap. | **SM3-PARTIAL**. Same machinery at 16³/8³ atlases; each extra grid adds its own pass set. | Great budget saver on both paths; on SM3 it multiplies pass count rather than pixels. |

Extra rows that matter for the full step:

| Stage | CPU verdict | SM3 verdict | Note |
|---|---|---|---|
| Turbulence curl-noise force | **CPU-OK** (~0.3-0.8 ms at 64³ threaded; field built once per seed) | **SM3-PARTIAL** (bake the noise into a 3D texture on CPU, sample it in the force pass) | No integer ops in ps_3_0 for the hash, so bake it. |
| Sub-grid turbulence | **CPU-OK** (cheap sin/cos pass) | **SM3-PARTIAL** (sin/cos exist; 1 pass) | Divergence-free by construction, so no projection needed. |
| CFL substep count | **CPU-OK** (~0.1 ms max over 64³ floats) | **IMPOSSIBLE at 60 fps** as a per-frame readback | No atomics in SM3; a downsample-chain reduction is possible, but `GetRenderTargetData` + `Lock` stalls the pipeline for a frame. Use fixed substeps. |
| Boundaries | **CPU-OK** (free) | **SM3-PARTIAL** (fold clamps into every fetch) | Cheaper than a separate pass. |
| Volume render (not simulation) | **CPU-OK but slow** (OpenEmber raymarches on CPU too) | **SM3-PARTIAL, the best SM3 use**: copy the atlas into a 3D texture once per frame, raymarch with hardware trilinear. | This is exactly what the existing postfx pass chain is good at. |

## 4. The SM3 ceiling in detail

What ps_3_0 gives us (local SM3 doc): 16 samplers, 224 float constants, 32 temps, 512-32768 instruction slots, no integer/bitwise ALU, `tex2Dlod`/`texldd` for explicit gradients, no scatter, no compute, no UAV, MRT only up to 4 (excluded by the brief).

What that means for a fluid solver:

1. **Every stage becomes a gather pass.** A cell reads its neighbours and writes itself. No stage needs scatter. This is why nothing is strictly impossible.
2. **A 2D slice atlas is mandatory.** D3D9 cannot bind a volume-texture slice as a render target (`SetRenderTarget` takes `IDirect3DSurface9`; a 3D texture level is an `IDirect3DVolume9`). Pack z-slices into a power-of-two 2D texture: 32³ -> 256x128, 64³ -> 512x512, 128³ -> 2048x1024.
3. **Manual trilinear.** Hardware bilinear would blend across atlas tile borders, so each sample is 8 point fetches with modular tile addressing (easy for power-of-two grids). R32F targets are point-filter-only on much hardware anyway.
4. **Precision.** A16B16G16R16F has a 10-bit mantissa. Jacobi pressure is a sum of small differences and will stall; R32F render targets should be queried and preferred for pressure. This is the biggest numerical risk.
5. **Pass count, not pixels.** At 64³ one pass is 262k pixels - trivial for any modern GPU. The cost is 20-35 render-target switches and draws per substep (~0.15-0.3 ms CPU at 5-10 us each), plus state save/restore around the game's device.
6. **No MRT** doubles to quadruples pass count versus packing outputs. Packing fields into RGBA channels of one target recovers a lot (velocity in RGB, density+temperature+fuel in RGB).
7. **No readback for gameplay.** If the game needs to know "is this object on fire", that number lives on the GPU. Either accept one-frame-late readbacks or mirror a coarse CPU copy.

Where SM3 actually wins: **raymarching the volume**. The density/temperature field is sampled dozens of times per pixel with hardware trilinear from a 3D texture; a GPU does that thousands of times faster than the CPU, and the existing postfx chain is already the right plumbing (hooks at `ColourFilter_switch` / `DrawFinalEffects`).

## 5. SM3 cost estimates

Assumptions: modern discrete/integrated GPU (2015+), native D3D9 or DXVK, pass overhead 5-10 us, 1 substep per frame, fields packed to minimize passes, plain 10-sweep Jacobi.

| Grid | Passes/substep | Pixels/substep | GPU time (est.) | CPU-side pass overhead |
|---|---:|---:|---:|---:|
| 32³ | ~21 | ~0.69 M | <0.05 ms | 0.1-0.2 ms |
| 64³ | ~21 | ~5.5 M | 0.1-0.5 ms | 0.1-0.2 ms |
| 128³ | ~21 | ~44 M | 1-4 ms | 0.1-0.2 ms |

With 20 Jacobi sweeps add ~10 passes (0.05-0.1 ms of overhead). With 4 substeps multiply the overhead by 4. Conclusion: **SM3 throughput is not the blocker at 32³-64³ on modern hardware.** The blockers are engineering (atlas, ping-pong, manual trilinear, state), precision (16F pressure), and integration (readbacks, game state), which is why the verdict is PARTIAL rather than OK.

## 6. CPU cost estimates in the ASI

Assumptions: modern 8-thread desktop, 1 substep, default 20 Jacobi (or the V-cycle), OpenEmber VM numbers scaled ~8x.

| Grid | Full substep (8T) | With CFL 3 substeps | Verdict at 60 fps |
|---|---:|---:|---|
| 32³ | 0.4-0.7 ms | 1-2 ms | **OK**, comfortable |
| 48³ | 1.2-2 ms | 3.5-6 ms | **OK** at 1-2 substeps |
| 64³ | 2.5-5 ms | 8-15 ms | **OK only at 1 substep** with threads + multigrid; over budget otherwise |

Notes:
- The CFL count is the hidden multiplier. At 64³ over a 4 m box (6.25 cm cells), a 10 m/s plume asks for ~5 substeps; the solver clamps to the ceiling. Cap it at 1-2 for 60 fps.
- The pressure solve dominates. Red-black Jacobi parallelizes cleanly; the V-cycle at 64³ is ~4 full-res sweeps plus coarse levels, roughly a 4-5x cut versus 20 sweeps.
- Half/quarter grids are the cheapest win: main 48³ with velocity and pressure effectively at half resolution and fuel at quarter costs about half of a full 48³ step.
- 32-bit address space is not a concern at these sizes (15-20 MB).

## 7. Recommendation

1. **Simulate on the CPU at 32³ (safe) or 48³/64³ (threaded, 1 substep, multigrid projection).** This is the only path that fits the 60 fps frame budget with margin.
2. **Render in SM3.** Copy the density/temperature atlas into a 3D texture once per frame and raymarch it in a ps_3_0 pass on the existing postfx chain.
3. **Use half/quarter field grids** before raising the main grid: density at half, fuel at quarter, velocity at half if the projection is the bottleneck.
4. **Skip the SM3 simulation** unless the CPU budget is truly unavailable. It is technically possible at 32³-64³ today, but it costs 20-35 passes per substep, needs R32F support for a stable pressure solve, and cannot feed gameplay values back without a stall.
5. **Keep MacCormack off at 64³** and keep substeps at 1-2. Both are frame-budget levers, not correctness requirements.
