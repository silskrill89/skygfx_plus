# SM3.0 / DX9 Optimization Rules

Derived from `docs/plans/dx9-sm30-limits.md` (full limits research, 2026-12-20).
Mandatory for every shader and render-path edit in this project.

## The budget is a floor, not a ceiling
- **512 instruction slots is only the guaranteed minimum for ps_3_0.** The real cap
  is `D3DCAPS9::MaxPixelShader30InstructionSlots` (up to 32768) and
  `MaxVertexShader30InstructionSlots` for vs_3_0. Query it at runtime
  (`pipelinecommon.cpp` already logs the cap) and gate heavy variants on it.
- **There is effectively NO limit on dependent texture reads** in ps_3_0. This is
  the one big non-restriction: chain texture-dependent math freely (IBL lookups,
  noise fetches, mask chains). Optimize ALU and gradient placement, not dependency depth.
- Constant registers: ps c0-c223, vs c0-c255. Real budget pressure for PBR
  light/matrix/material data. Pack 4-float blocks; never waste a register on a
  constant the shader does not read.

## Hard restrictions (violate these = silent miscompile or forced unroll)
1. **No dynamic constant indexing** in ps_3_0 (`c#` RelAddr = No). Only `v#` can be
   indexed, by `aL` inside a loop. For per-index data use a texture lookup, an
   if-chain, or a select - never `c[aL + n]`.
2. **No gradient ops in per-pixel-varying flow control**: `texld`/`texldb`/`texldp`
   with a temp UV, `dsx`, `dsy` are illegal inside a varying branch. Predication
   counts as flow control. Hoist the UV computation or use `texldd`/`texldl`.
3. Arrays written in one loop and read in another force full unroll (X3550).
   Regenerate the value inline instead (proven 5.7-5.9× slot reductions here).
4. `break`/`continue` in a loop with a gradient op forces unroll (X3553). Use
   branchless masks (`step`/`saturate`) and let `[loop]`/`rep` stay a loop.
5. `normalize(x + 1e-7)` is NOT a guard. Use `len > 1e-7 ? x/len : fallback`.
6. Loops: nesting <= 4, count via `i#` in [0,255], no straddling if/loop blocks.

## Cost table (slot counts, plan accordingly)
| Op | Slots | Op | Slots |
|----|-------|----|-------|
| texld 2D | 1 | pow | 3 |
| texld cube | 4 | sincos | 8 |
| texldb | 6 | nrm | 3 |
| texldl cube | 5 | if/loop/rep | 3 (+2 close) |

- Cube fetches are 4× a 2D fetch: share IBL/env samples across branches; sample once.
- Prefer ALU hashes (Hoskins/WaterHash2 pattern) over `frac(sin(...))`; ban `sin`
  chains in procedural noise.
- 32 temp registers, 3 read ports: expressions reading >3 distinct temps force
  extra `mov`s. Reuse temporaries; fold constants CPU-side.

## Shader-level rules
- Every `normalize()` zero-length guarded; every division epsilon-guarded
  (`max(denom, 1e-7)`); NaN renders BLACK in SM3.0.
- Use `saturate()` on every `pow` base.
- Decode per-draw uniform bitmasks ONCE per pixel (not in a helper called 9×).
- Guard per-light BRDF bodies on light-colour magnitude; skip black lights.
- Cap unrolled light loops to the 2 nearest when indices are dynamic.
- Share ONE noise base: `Noise.hlsl` (tile-backed s9, ALU fallback) for clouds, SSAO
  grain, film grain - a single hash family so grain patterns match across effects.
- Pack data when a pass owns the texture: e.g. depth into `colorTex.a` saves a whole
  fetch per tap (needs the CPU-side RT format change - schedule it, don't hack it).

## Verification workflow (every shader lane)
1. `fxc /T ps_3_0 /E <entry> /Fc out.asm` - read `approximately N instruction slots`.
2. Record before/after slot counts and texld counts in the lane report.
3. `python tools/fast_build.py --check-shaders` is the project gate (96 entries).
4. Keep the slot table in `pipelinecommon.cpp` updated when counts change (it is
   hand-maintained and has been stale - treat it as documentation, verify with fxc).
5. If a variant exceeds the guaranteed 512, add a caps check at load time.
