# DX9 Shader Model 3.0 (ps_3_0 / vs_3_0) limits and restrictions

Reference for every shader lane in this project. All facts below are from Microsoft Learn pages
(URLs in [References](#references)) unless marked **project**.
Compiled profile: `ps_3_0` / `vs_3_0` (SM3.0, D3D9c only, no SM4/5 features).

## 0. TL;DR for this codebase

- **512 instruction slots is the guaranteed minimum**, not the maximum. Real cap comes from
  `D3DCAPS9.MaxPixelShader30InstructionSlots` / `MaxVertexShader30InstructionSlots` (up to 32768).
  Seven of our shaders are already above 512 (section 8) and will fail to create on any device that
  reports exactly 512.
- **Constant budget is the binding limit for PBR**: 224 `c#` registers in ps_3_0, 256 in vs_3_0.
- **No dynamic constant indexing in pixel shaders at all**: `c#` relative addressing is "No" in ps_3_0.
  Only `v#` can be indexed, and only by `aL` inside a `loop` block.
- **Gradient ops cannot live inside per-pixel-varying flow control** (`texld`/`texldb`/`texldp` with a
  temp-register UV, `dsx`, `dsy`). Predication counts as flow control.
- **Slot costs are not 1 per line**: cube-map `texld` = 4, `texldb` = 6, `texldl` = 2 (5 cube),
  `texldd` = 3, `pow` = 3, `sincos` = 8, `nrm` = 3, `if`/`loop`/`rep` = 3 (+2 `endloop`/`endrep`).
- **Dependent reads are free in ps_3_0** (no dependent-read limit, no texture-instruction limit) -
  this is the main thing ps_3_0 buys over ps_2_0.
- **project**: our shaders currently use no `loop`/`rep`/`aL` and no vertex textures (grep is empty),
  so flow-control limits only bite via conditionals around texture fetches.

## 1. Guaranteed vs actual capabilities

| Feature | Guaranteed for SM3.0 | Cap field / register | Actual max | Notes |
|---|---|---|---|---|
| Pixel shader instruction slots | 512 | `MaxPixelShader30InstructionSlots` | 32768 | static code size, not executed count |
| Vertex shader instruction slots | 512 | `MaxVertexShader30InstructionSlots` | 32768 | |
| Pixel shader executed instructions | 2^16 | `MaxPShaderInstructionsExecuted` | driver | cap while looping |
| Vertex shader executed instructions | 0xFFFF | `MaxVShaderInstructionsExecuted` | driver | cap while looping |
| Pixel shader constants | 224 (`c0`-`c223`) | fixed for ps_3_0 | 224 | `def`/`defi`/`defb` consume this |
| Vertex shader constants | 256 | `MaxVertexShaderConst` | >= 256 | |
| Temporary registers | 32 | fixed | 32 | 3 read ports each |
| Pixel samplers | 16 (`s0`-`s15`) | fixed | 16 | one fetch per instruction |
| Vertex samplers | 4 | fixed | 4 | vertex textures |
| Dynamic flow nesting | 24 | `D3DPSHADERCAPS2_0.DynamicFlowControlDepth` | 24 | if_comp / if_pred / break_comp |
| Static flow nesting | 24 | `StaticFlowControlDepth` | 24 | if bool |
| loop/rep nesting | 4 | `StaticFlowControlDepth` | 4 | |
| call nesting | 4 | `StaticFlowControlDepth` | 4 | independent of loop limit |
| Simultaneous render targets | 1 | `NumSimultaneousRTs` | 4 (ps_3_0 has oC0-oC3) | no AA with MRT |
| Predication | supported | `p0` + `setp_comp` | - | |

`GetDeviceCaps` is the only truth at runtime. **project**: `makePS` already logs
`MaxPixelShader30InstructionSlots` once (`src/render/pipelinecommon.cpp:743-765`).

## 2. Register budget

### Pixel shader ps_3_0

| Register | Count | R/W | Read ports | Relative addressing |
|---|---|---|---|---|
| `v#` input | 10 | R | 1 | `aL` (inside loop only) |
| `r#` temp | 32 | R/W | 3 | No |
| `c#` constant float | 224 | R | 1 | **No** |
| `i#` constant int | 16 | R | 1 | No |
| `b#` constant bool | 16 | R | 1 | No |
| `p0` predicate | 1 | R | 1 | No |
| `s#` sampler | 16 | R | 1 | No |
| `vFace` | 1 | R | - | only in `setp_comp`, `if_comp`, `break_comp`; only sign is valid |
| `vPos` | 1 | R | - | declared mask must be `.x`, `.y` or `.xy` |
| `aL` loop counter | 1 | R | - | invalid outside `loop` |
| `oC#` output colour | oC0-oC3 | W | - | up to 4 MRTs |
| `oDepth` | 1 | W | - | |

- Input `v#` is fully floating point in ps_3_0; `t#` was merged into it; semantics come from `dcl`.
- 3 read ports on `r#` means one instruction can read at most 3 *distinct* temp registers.
- `abs` on constants is all-or-nothing in ps_3_0 (either every `c#` source uses `abs`, or none does).

### Vertex shader vs_3_0

| Register | Count | R/W | Relative addressing |
|---|---|---|---|
| `v#` input | 16 | R | `a0`/`aL` |
| `r#` temp | 32 | R/W | No |
| `c#` constant | `MaxVertexShaderConst` (>=256) | R | `a0`/`aL` |
| `a0` address | 1 | R/W | No |
| `b#` bool | 16 | R | No |
| `i#` int | 16 | R | No |
| `aL` loop counter | 1 | R | No |
| `p0` predicate | 1 | R/W | No |
| `s#` sampler | 4 | R | No |
| `o#` output | 12 | W | `aL` |

- vs_3_0 can index input `v#`, output `o#` and constants `c#` with `aL`; ps_3_0 can only index `v#`.
- Output values that vary under *dynamic* branching are undefined/unpredictable across hardware -
  only static flow control may vary vertex outputs.

## 3. Instruction slots

A slot is one static instruction in the compiled program. Costs from the ps_3_0 instruction table:

| Cost | Instructions |
|---|---|
| 0 | `dcl_*`, `def`, `defb`, `defi`, `label`, `ps` (version) |
| 1 | `abs`, `add`, `break`, `cmp`, `dp3`, `dp4`, `else`, `endif`, `exp`, `frc`, `log`, `mad`, `max`, `min`, `mov`, `mul`, `nop`, `rcp`, `rsq`, `setp_comp`, `sub`, `texld` (2D/volume, **4 cube**) |
| 2 | `crs dp2add dsx dsy endloop endrep lrp m3x2 texkill texldl` (2D, **5 cube**), `call` |
| 3 | `break_comp breakp callnz if bool if_comp if_pred loop m3x3 m4x3 nrm pow rep texldd texldp` (**4 cube**) |
| 4 | `m3x4 m4x4` |
| 6 | `texldb` |
| 8 | `sincos` |

Also: `endloop`/`endrep` = 2; `if_*` = 3 plus `endif` = 1; `else` = 1.
Slot counting is done by the compiler on the final asm - macros, `#define`s and helper functions are
inlined and counted after expansion.

Rules that matter:

- **Slots are static code size.** A loop body is counted once, no matter how many iterations run.
  Loops therefore cut slots but not executed instructions.
- Executed instructions are separately capped (`MaxPShaderInstructionsExecuted`, >= 65536).
- Cube-map samples cost 4 slots (texld), 5 (texldl) or 4 (texldp) instead of 1/2/3.
  **project**: IBL cubemap fetches in the PBR shaders are the most expensive single instruction class.
- The number of texture instructions is unlimited in ps_3_0 (no ps_2_0-style phase limit).
- `nrm` is 3 slots; `rsq` + `mul` is 2 slots, so a guarded manual normalize is both cheaper and NaN-safe.
- `pow` (3) is literally `exp(y*log(x))` with `abs(x)`; `sincos` (8) is the most expensive ALU op.

## 4. Flow control

Supported in ps_3_0 and vs_3_0: `if bool`, `if_comp`, `if_pred`, `else`, `endif`, `rep`, `endrep`,
`loop`, `endloop`, `break`, `break_comp`, `breakp`, `call`, `callnz`, `ret`, `setp_comp`, predication.

- **Iteration counts**: `rep i#` and `loop aL, i#` use an integer constant register.
  `i#.x` = count [0,255], `i#.y` = start [0,255], `i#.z` = stride [-128,127], `i#.w` = 0.
  Because it is an `i#` register, the count can be set at runtime with `SetPixelShaderConstantI` -
  but only through `i#`, never by arithmetic on `aL`.
- `aL` is the loop counter, valid only inside the enclosing `loop`, and is the only thing that can
  index `v#` in ps_3_0. Nothing else can be indexed in a pixel shader.
- Loop/rep blocks must be entirely inside an `if` block or entirely surround it (no straddling).
- Nesting limits (ps_3_0 and vs_3_0): if 24 static / 24 dynamic, loop+rep 4, call 4.
- **Predication** (`setp_comp` + `@p0` on an instruction) is supported. Instruction predication counts
  as flow control for the gradient rules in section 6.
- Dynamic branching skips instructions on hardware, but divergent pixels in a quad serialize both
  paths; on 2x2 quad hardware the branch is only a win when a whole quad takes the same path.
- `break_comp`/`breakp` cost 3 slots, `if_*` 3 slots - a 1-2 instruction branch is cheaper as
  predication or `cmp`/`lrp` select than as an `if`.

## 5. Texture sampling

| Instruction | Slots (2D) | Slots (cube) | Coordinates | In ps_3_0 |
|---|---|---|---|---|
| `texld` | 1 | 4 | `.xy` (2D), `.xyz` (cube/volume); swizzle allowed on src0/src1 | gradients from neighboring pixels |
| `texldp` | 3 | 4 | `.xyw` (2D), `.xyzw` (cube); divides by `.w` before sampling | gradients |
| `texldb` | 6 | - | `.xyw`/`.xyzw`; `.w` biases LOD, ps_3_0 range [-16,+15] | gradients + bias |
| `texldl` | 2 | 5 | `.w` is the explicit LOD | no gradients - legal anywhere |
| `texldd` | 3 | - | src2/src3 are explicit x/y gradients | no gradients - legal anywhere |

- `src1` must be a declared sampler `s#`; one sampler read per instruction.
- ps_3_0: no dependent-read limit and no texture-instruction limit. Dependency chains through `r#`
  are free slot-wise (they still cost latency).
- If a sampler is declared but no texture is bound, the fetch returns 0001.
- Sampling a texture with fewer dimensions than declared is legal (extra coords ignored); more is illegal.
- **Vertex textures (vs_3_0)**: only `texldl` (LOD must be supplied), 4 samplers
  (`D3DVERTEXTEXTURESAMPLER0-3`), no anisotropic filtering, `D3DSAMP_DMAPOFFSET` ignored, format must
  pass `CheckDeviceFormat(..., D3DUSAGE_QUERY_VERTEXTEXTURE, ...)`, point filtering is the only
  guaranteed filter. Software vertex processing needs the scratch pool.

## 6. Gradient / derivative restrictions (the one that silently breaks shaders)

`dsx`/`dsy` (2 slots each) and gradient-computing samples (`texld`, `texldb`, `texldp`) are illegal
inside flow control that can vary per pixel when their operand is shader-computed:

- Illegal inside varying flow control when the UV/operand is a **temporary register**:
  `texld`, `texldb`, `texldp`, `dsx`, `dsy`.
- Legal anywhere when the operand is a **read-only input** (interpolated `v#`), or for `texldl`
  (explicit LOD) and `texldd` (explicit gradients).
- Predication is treated as flow control, so `@p0 texld r0, r1, s0` with `r1` computed is illegal.
- The compiler validates this strictly: even a branch that "looks" uniform across a primitive is
  rejected if the condition is a pixel-shader-computed value, and even if the gradient source is not
  modified in the branches.
- All source registers must be initialized on every path before a gradient is taken; this is not
  validated for you.

Practical escapes: compute UVs (and `dsx`/`dsy`) outside the branch, then `texldd` inside; or use
`texldl` with an explicit LOD; or move the fetch out of the branch and select the result.

## 7. Killer restrictions checklist

1. **512 guaranteed ps slots** - anything above that is hardware-dependent (we have 7 such shaders).
2. **224 ps constants** - PBR light arrays + matrices + material data compete for this.
3. **No dynamic constant indexing in ps_3_0** - `c#` relative addressing is unsupported. Options:
   texture lookup, `if` chain, or predicated selects.
4. **32 temps, 3 read ports** - big unrolled blocks spill into extra movs which cost slots.
5. **Gradient ops in varying flow control** - compile error, see section 6.
6. **Cube-map `texld` = 4 slots** - env/IBL sampling is expensive; `texldl` cube = 5.
7. **`texldb` = 6 slots** - prefer `texldl` when LOD is computable.
8. **`pow` = 3, `sincos` = 8, `nrm` = 3** - don't put these in inner loops.
9. **Loop nesting 4, rep max 255** - `i#`-driven only; no arithmetic loop counters.
10. **MRT**: all targets same size, same bit depth unless capped, no antialiasing, blending/fog
    caveats unless `D3DPMISCCAPS_MRTPOSTPIXELSHADERBLENDING`.
11. **`vFace`** only in `setp_comp`/`if_comp`/`break_comp`, sign only.
12. **vs outputs under dynamic branching are undefined** across hardware.
13. **4 vertex samplers, point filter only guaranteed** for vertex textures.
14. **Not a restriction**: dependent reads are unlimited in ps_3_0 - use them freely.

## 8. Project cross-check

### The slot table in `pipelinecommon.cpp`

`src/render/pipelinecommon.cpp:743-765` logs the device cap once and correlates it with a hardcoded
list:

```
known-large ps_3_0: SSAO_Temporal 1247, VehiclePBR_Modern 1199,
BuildingPBRPS 1110, SSAO 1099, Rubber 657, DynamicSky 613, SSS_Blur 592
```

This list is a manually maintained string literal (**stale per the 2026-12-19 audit** - it only covers
seven shaders and is not regenerated by the build). It is a diagnostic aid only; the authoritative
number is the FXC asm dump for each entry point (section 10). Treat any shader not in the list as
unmeasured.

### Shaders above the 512 guaranteed minimum

From the list above: `SSAO_Temporal` (1247), `VehiclePBR_Modern` (1199), `BuildingPBRPS` (1110),
`SSAO` (1099), `Rubber_Vehicle_Modern` (657), `DynamicSky` (613), `SSS_Blur` (592).
All seven exceed 512; the first four exceed 1024. On any device reporting exactly 512 slots, creation
of these shaders fails and `makePS` leaves the handle NULL (logged as a warning). Modern NVIDIA/AMD
drivers typically report 32768; Intel and older parts may not.

### Shader inventory (measured today, not from the brief)

- `resources/resource.h` / `resources/resource.rc`: **89** `IDR_*` shader resources.
- `shaders/ps` + `shaders/vs`: **107** HLSL files (**115** including `shaders/include`).
- `tools/fast_build.py` `multi_entry`: **18** compiled outputs from shared sources
  (`vehiclePipeVS.hlsl`, `VehiclePBR_Modern.hlsl`, `Water_Parallax.hlsl`).
- The brief's "96 shader entries" does not match the tree; use 89 resources / 107 sources.
- No `loop`/`rep`/`aL`/`[aL]` usage and no `texldl` in `shaders/vs` (grep empty) - no vertex textures
  and no dynamic loops anywhere yet.

## 9. Optimization checklist

| Limit / restriction | Pattern to use | Verify |
|---|---|---|
| 512 guaranteed ps slots | Target <= 512 for portability or gate on cap. Split a pass, move constant math to a lookup texture, replace unrolled blocks with `rep`/`loop`. | `fxc /Fc` slot summary per entry point |
| cube `texld` = 4 slots | If slot-bound, pack env/IBL into a 2D equirect/octahedral map (1 slot) or sample at lower frequency. | asm dump shows `texld ... cube` cost |
| `texldb` = 6 | Use `texldl` with a computed LOD (2 slots) or plain `texld` when bias can be folded into the sampler state. | slot count in asm |
| `pow` = 3, `sincos` = 8 | Polynomial approximations, LUT textures, or precompute per-vertex/per-frame constants. | asm instruction count |
| `nrm` = 3 | `rsq` + `mul` with a `max(len2, 1e-7)` guard (2 slots, NaN-safe). | asm |
| 224 ps constants | Pack 3 floats + flag into one `c#`; keep light arrays in the smallest float4 layout; use `defi`/`defb` only when needed. | FXC constant table (`/Fc` lists `c#` usage) |
| Dynamic constant index | Impossible in ps_3_0. Use a 1D/2D lookup texture, an `if` chain, or `cmp`/`lrp` selects. | compile error if attempted |
| Gradient in flow control | Hoist UV/derivative computation out of the branch, then `texldd` inside; or `texldl`. | FXC error |
| Dependent reads | Free in ps_3_0 - chain as needed; only watch latency, not slots. | - |
| Short `if` blocks | Predication (`setp_comp` + `@p0`) or `cmp`/`lrp` instead of `if` (3) + `endif` (1). | asm |
| Loops | `rep i#` when the count is uniform; `loop aL, i#` only when indexing `v#`; keep nesting <= 4; gradient rules apply inside. | asm + runtime |
| `v#` indexing | Only `aL` inside `loop`; otherwise unroll or use a texture. | asm |
| MRT | Write only the `oC#` actually consumed; never rely on AA; ensure same-size targets. | runtime |
| Vertex textures | Only if a real win: 4 samplers, `texldl`, point filter, scratch pool for SW. | caps query |
| Precision | `_pp`/half only for colour-ish math, never for positions, UVs, or depth reconstruction. Docs label log/exp/pow "full precision"; exact tolerances are in the D3D9 conformance spec, so assume no fp32 guarantee and test on target. | visual + reference device |
| Temp pressure | Reuse `r#`; remember 3 read ports - a 4-distinct-temp expression costs extra `mov`s. | asm |

## 10. Verification workflow

Per entry point (FXC path from `AGENTS.md`):

```bash
"C:\Program Files (x86)\Microsoft DirectX SDK (June 2010)\Utilities\bin\x86\fxc.exe" \
  /T ps_3_0 /E main /Fc out.asm /I shaders/include shaders/ps/VehiclePBR_Modern.hlsl
```

- `/Fc` writes the asm listing; its trailing summary comment reports the slot count
  ("approximately N instruction slots used (x texture, y arithmetic)"). That number is what the
  runtime caps check.
- Compile every entry point of multi-entry files (`main`, `main_specCarFx`, `main_mobileVehicle`,
  `main_building`, `main_rubber`, `main_normMapVehicle`, `main_ps2EnvSpecFx`) - the cap is per
  compiled shader, not per source file.
- Repo build: `python tools/fast_build.py --shaders`; deploy path and logs in `AGENTS.md`.
- Runtime check: `MaxPixelShader30InstructionSlots` / `MaxVertexShader30InstructionSlots` in the
  existing one-shot log, plus `makePS` creation failures in `skygfx_dbg.log`.
- Regenerate the "known-large" list from the `/Fc` summaries rather than hand-editing the string.

## References

- ps_3_0 overview: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-3-0
- vs_3_0 overview: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-vs-3-0
- ps_3_0 registers: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-registers-ps-3-0
- vs_3_0 registers: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-vs-registers-vs-3-0
- ps_3_0 instruction set + slot costs: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-instructions-ps-3-0
- Flow control limitations (nesting, gradients): https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-instructions-flow-control
- D3DCAPS9 (slot caps, executed caps, NumSimultaneousRTs): https://learn.microsoft.com/en-us/windows/win32/api/d3d9caps/ns-d3d9caps-d3dcaps9
- Multiple Render Targets: https://learn.microsoft.com/en-us/windows/win32/direct3d9/multiple-render-targets
- Vertex Textures in vs_3_0: https://learn.microsoft.com/en-us/windows/win32/direct3d9/vertex-textures-in-vs-3-0
- texld (ps_2_0 and up): https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/texld---ps-2-0
- texldl: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/texldl---ps
- texldb: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/texldb---ps
- texldp: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/texldp---ps
- texldd: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/texldd---ps
- dsx: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dsx---ps
- rep: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/rep---ps
- loop: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/loop---ps
- aL loop counter: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-registers-loop-counter
- pow: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/pow---ps
- Source register modifiers: https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-registers-modifiers-source
