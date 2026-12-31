# SM3.0 / D3D9 Limits and Restrictions

Practical reference for the `ps_3_0` / `vs_3_0` shaders and D3D9 device code in skygfx_plus.

- **Official limits** come from Microsoft Learn (links in [References](#8-references)).
- **Repo numbers** were measured with the June 2010 FXC on 2026-12-20 and are a
  snapshot: shaders are edited concurrently, so re-measure before gating on them
  (see [Repo evidence](#6-repo-evidence-and-stale-bookkeeping)).
- `fast_build.py` compiles every `shaders/ps/*.hlsl` as `ps_3_0` and every
  `shaders/vs/*.hlsl` as `vs_3_0` (`tools/fast_build.py:356`), with the multi-entry
  list at `tools/fast_build.py:386-407`.

---

## 0. Rules that actually bite in this repo

1. **512 is the only slot count you may assume.** ps_3_0/vs_3_0 devices are
   required to support *at least* 512 instruction slots; `D3DCAPS9` may report
   up to 32768 (`MaxPixelShader30InstructionSlots` /
   `MaxVertexShader30InstructionSlots`).
2. **The current PS shaders already exceed that floor.** The largest measured
   shader is `VehiclePBR_Modern` at **1014 slots** (≈2× the guaranteed minimum).
   Many others are between 400 and 970. A 512-slot device cannot create them.
3. **FXC success is not device success.** FXC validates against the profile
   (up to 32768 slots for ps_3_0); `CreatePixelShader` validates against the
   actual device cap. The runtime failure path is `makePS` in
   `src/render/pipelinecommon.cpp:743-787`.
4. **No gradient sampling in varying flow control.** `tex2D`/`texld` inside a
   per-pixel branch or a loop with `break` forces unrolling (X3553) or is
   rejected. Use `tex2Dlod`/`texldd` or a constant bound + `[loop]` +
   branchless mask (`shaders/ps/GodRays.hlsl:56-63`).
5. **No `oC#`/`oDepth` writes inside dynamic flow control or predication**
   (ps_3_0 rule; static flow control is fine).
6. **Sizes:** 16 PS samplers, 4 VS samplers, 224 PS float constants,
   256 VS float constants, 32 temps each, 4 render targets.
7. **Treat `half` as `float`.** D3D9 SM3 has no 16-bit ALU; do not rely on
   `half` for precision or bandwidth.
8. **Depth/format features are queried, never assumed.** INTZ, float render
   targets, sRGB, VTF and MRT blending all need `CheckDeviceFormat`.

---

## 1. ps_3_0 / vs_3_0 hard limits

| Limit | ps_3_0 | vs_3_0 | Notes |
|---|---|---|---|
| Instruction slots (static) | 512 minimum, up to `MaxPixelShader30InstructionSlots` (max 32768) | 512 minimum, up to `MaxVertexShader30InstructionSlots` (max 32768) | Per-shader cap; enforced at create time |
| Executed instructions | `MaxPShaderInstructionsExecuted` ≥ 2^16 | `MaxVShaderInstructionsExecuted` ≥ 0xFFFF | Dynamic loops can execute far more than the static slot count |
| Float constants | 224 (`c0`-`c223`) | `MaxVertexShaderConst` ≥ 256 (`c0`-`c255`) | D3D9 has no geometry shaders, so VS gets the full 256 |
| Integer constants | 16 (`i0`-`i15`) | 16 (`i0`-`i15`) | Used as loop counters |
| Boolean constants | 16 (`b0`-`b15`) | 16 (`b0`-`b15`) | |
| Temporary registers | 32 (`r0`-`r31`) | 32 (`r0`-`r31`) | |
| Predicate register | 1 (`p0`) | 1 (`p0`) | `setp` + predicated instructions |
| Address / loop registers | `aL` | `a0`, `aL` | `aL` is the loop counter; valid only inside a loop |
| Input registers | 10 `v#`, plus `vPos`, `vFace` | 16 `v#` | All inputs need `dcl` in SM3 |
| Output registers | `oC0`-`oC3`, `oDepth` | 12 `o#` | VS must fully write POSITION |
| Samplers / texture stages | 16 (`s0`-`s15`) | 4 (`s0`-`s3`) | VS stages are `D3DVERTEXTEXTURESAMPLER0..3` |
| Texture fetch | `texld`, `texldb`, `texldp`, `texldd`, `texldl`; no texture-instruction limit, no dependent-read limit | `texldl` only (explicit LOD) | No derivatives in VS |
| Derivatives | `dsx`, `dsy`, `texldd` | none | |
| Dynamic flow control nesting | 24 | 24 | `if_comp`, `if_pred`, `break_comp`, … |
| Static `if` nesting | 24 | 24 | |
| Loop/`rep` nesting | 4 | 4 | Independent of call depth |
| `call`/`callnz` nesting | 4 | 4 | Independent of loop depth |
| MRT | 4 render targets (`oC0`-`oC3`), `NumSimultaneousRTs` | n/a | Requires post-pixel-shader blending query for blending |

### Registers and precision

- PS float constants are 224 four-component vectors; VS constants are at least
  256. Exceeding the bank is a hard compile error (`X4507`).
- `half` is a language-compatibility type. Microsoft documents the D3D10
  mapping to `float`; FXC also lowers it to 32-bit float in practice on
  ps_3_0/vs_3_0, because SM3 has no half-precision ALU. Do not rely on the D3D9
  mapping being anything else. `min16float`/`min10float` are not supported by
  ps_3_0 (`X3703` class).
- `int`/`bool` constants live in separate banks (`i#`, `b#`) and are limited to
  16 each.

### Samplers and texture fetch

- PS: 16 sampler registers, each bound to texture stage 0-15. No limit on the
  number of texture instructions and no dependent-read limit for ps_3_0.
- VS: 4 sampler registers, mapped to `D3DVERTEXTEXTURESAMPLER0..3`. Only
  `texldl` (explicit LOD) is allowed. The four stages are separate from the PS
  samplers and from the displacement-map sampler. VTF format support is queried
  with `CheckDeviceFormat(..., D3DUSAGE_QUERY_VERTEXTEXTURE, ...)`; only point
  filtering is guaranteed (`VertexTextureFilterCaps`). Software vertex
  processing requires the scratch pool.
- A texture cannot be a render target and a sampler at the same time. The
  depth hook enforces the same rule for INTZ (`src/render/depthhook.cpp:199-240`).

### Flow control rules

- Maximum nesting: 24 dynamic, 24 static `if`, 4 loop/`rep`, 4 call.
- `loop`/`endloop` uses `aL`; `rep` uses an `i#` constant.
- Predication (`setp` + `@p0`) is supported in both profiles.
- **Gradient rule:** `texld`/`texldb`/`texldp`/`dsx`/`dsy` inside flow control that
  can vary per pixel is illegal unless the coordinate/operand is a read-only
  quantity or the instruction is `texldd`/`texldl`. This is enforced by shader
  validation; the workaround is to compute gradients outside the branch or use
  explicit-gradient/level instructions.
- **Output rule (ps_3_0):** `oC#` and `oDepth` cannot be written inside dynamic
  flow control or predication. Writes inside static flow control are allowed.
  `oC#` may be written multiple times; the final contents win.

### vPos, vFace, centroid

- `vPos` (ps_3_0): pixel coordinates in `x,y`; `z,w` undefined. Requires `dcl`
  and a mask of exactly `.x`, `.y` or `.xy`.
- `vFace` (ps_3_0): sign only; positive = front face, negative = back face.
  Requires `dcl`; only usable with `setp_comp`, `if_comp` or `break_comp`.
  Undefined for lines and points.
- `centroid` is an input-declaration modifier (centroid interpolation under
  MSAA), not a separate register. It matters only for multisampled geometry
  passes; the full-screen postfx quads do not need it.

### MRT and depth output

- ps_3_0 can write `oC0`-`oC3` (4 render targets). All MRT surfaces must have
  the same bit depth and dimensions. No antialiasing. Post-pixel-shader
  operations (blending, alpha test, fog, dithering, color-write mask) are
  optional: query `D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING` per format and check
  `D3DPMISCCAPS_MRTPOSTPIXELSHADERBLENDING`.
- `oDepth` writes depth from the PS. It is not available in VS and is subject to
  the dynamic-flow-control write restriction above. Writing depth can defeat
  early-Z, so keep it out of passes that do not need it.
- This tree currently uses **no** MRT outputs: no compiled shader writes
  `oC1`-`oC3`. (`COLOR1` appears widely, but only as an input/interpolator
  semantic, not as a second render-target output.) There is also no VS texture
  fetch.

---

## 2. Device caps and format queries

Use `IDirect3D9::CheckDeviceFormat` for formats/usages and
`CheckDepthStencilMatch` for depth/RT compatibility. Relevant `D3DUSAGE_QUERY`
flags:

| Query | What it answers |
|---|---|
| `D3DUSAGE_QUERY_FILTER` | Format supports filtering other than point |
| `D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING` | Alpha test, fog, RT blending, color-write enable, dithering |
| `D3DUSAGE_QUERY_SRGBREAD` / `_SRGBWRITE` | Gamma-corrected read/write |
| `D3DUSAGE_QUERY_VERTEXTEXTURE` | Format usable as a vertex texture |
| `D3DUSAGE_QUERY_WRAPANDMIP` | Wrapping and mip-mapping |

`D3DUSAGE_RENDERTARGET` / `D3DUSAGE_DEPTHSTENCIL` are creation usages that can
also be passed to `CheckDeviceFormat` to test a format.

### Caps fields that matter

- `MaxPixelShader30InstructionSlots`, `MaxVertexShader30InstructionSlots`:
  the real per-device slot ceilings (512..32768).
- `MaxVertexShaderConst`: VS float constant count (≥256 for vs_3_0).
- `NumSimultaneousRTs`: 1..4.
- `MaxPShaderInstructionsExecuted`, `MaxVShaderInstructionsExecuted`: dynamic
  execution ceilings.
- `VertexTextureFilterCaps`: VTF filtering (point guaranteed).
- `D3DPSHADERCAPS2_0` / `D3DVSHADERCAPS2_0` (`PS20Caps`, `VS20Caps`) describe
  **ps_2_x / vs_2_x**, not ps_3_0/vs_3_0. In particular, do not use
  `PS20Caps.NumInstructionSlots` for a ps_3_0 budget; use
  `MaxPixelShader30InstructionSlots`.

### Depth formats and INTZ

- Microsoft-enumerated depth formats: `D3DFMT_D16`, `D15S1`, `D24X8`,
  `D24S8`, `D24X4S4`, `D32`, `D32F_LOCKABLE`, `D24FS8`, `D16_LOCKABLE` (plus the
  D3D9Ex lockable variants `D32_LOCKABLE` / `S8_LOCKABLE`).
- `INTZ` is **not** in the `D3DFORMAT` enum. It is an IHV FOURCC
  (`MAKEFOURCC('I','N','T','Z')`) supported on a card-by-card basis. Always test
  it with `CheckDeviceFormat`, exactly as `src/render/depthhook.cpp:121-126`
  does (adapter format `X8R8G8B8`, usage `D3DUSAGE_DEPTHSTENCIL`, type
  `D3DRTYPE_TEXTURE`). The hook also refuses to substitute INTZ for a
  multisampled or stencil-carrying depth surface (`depthhook.cpp:320-337`).
- Depth surfaces used as textures need `D3DUSAGE_DEPTHSTENCIL`; sampling and
  depth-stencil binding are mutually exclusive (feedback hazard).

### Float render targets and sRGB

- `D3DFMT_A16B16G16R16F` exists in the enum, but render-target support must
  still be checked with `D3DUSAGE_RENDERTARGET`. Blending on float RTs usually
  fails `D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING`; Microsoft's own
  `CheckDeviceFormat` example says to expect failure for all floating-point
  render targets.
- `src/render/postfx.cpp:3918-3928` creates the FX scratch as A16B16G16R16F when
  enabled and falls back to A8R8G8B8 on create failure. That is the right
  pattern: query or fail gracefully, never assume.
- sRGB read/write is per-format; the tone map is the only linear-to-sRGB encode
  point in this pipeline (`postfx.cpp:878`, `905`).

---

## 3. FXC warnings that matter

FXC code constants are documented in `CompErrors.h` on Microsoft Learn
(see References). Roughly: 3xxx are parse/code-generation diagnostics
(errors and warnings), 45xx are mapping/lowering errors, and 5608/5609 are
backend slot errors. A warning is only noise if you have read the generated
assembly and confirmed the slot count did not grow.

| Code | Official name / meaning | Typical trigger here | Fix |
|---|---|---|---|
| **X3553** | `WAR_GRADIENT_WITH_BREAK` - can't use gradient instructions in loops with break | A loop containing `break` and a `tex2D` (implicit derivative). FXC must flatten or unroll. | Use `tex2Dlod`/`texldd`; or constant bound + `[loop]` + branchless mask (`GodRays.hlsl:56-63`); or sample outside the loop |
| **X3550** | `WAR_ARRAY_INDEX_MUST_BE_LITERAL` - array index must be literal, loop forced to unroll | Writing an array element with a loop index that is not natively addressable (`kernel[i] = …` at `SSAO_ps20.hlsl:87`, `SSAO_VertexDepth.hlsl:84`) | Avoid array l-values in loops; use separate scalars or a fully constant-index unrolled loop; check the unrolled slot count |
| **X3078** | `ERR_REDEFINITION_LOOP_CONTROL` - loop control variable conflicts with outer declaration | Re-declaring `for (int i …)` in a second loop in the same scope (`SSAO_ps20.hlsl:92`, `SSAO_VertexDepth.hlsl:89`) | Rename the inner variable (`j`, `k`) |
| **X4500** | `ERR_GEN_NOT_YET_IMPLEMENTED` - feature not implemented; observed message: "overlapping register semantics not yet implemented 'c1'" | Explicit `register(...)` ranges overlap (a `float4x4` at `c1` overlaps `c0`-`c3`), or two mutually exclusive `#if` paths claim the same sampler/register | Give each binding a non-overlapping range, or guard the declarations with `#if !defined(...)` |
| **X3206** | `WAR_ELT_TRUNCATION` - implicit truncation of vector type | Assigning `float4`/`float3` to a scalar or smaller vector, often through `tex2D` results | Make the swizzle explicit (`.rgb`, `.x`) or widen the destination |
| **X5608** | Backend: "Compiled shader code uses too many arithmetic instruction slots (N). Max allowed by the target (…) is M." | Arithmetic slots exceed the target limit. Seen on ps_2_0 (64 arithmetic). For ps_3_0 FXC allows up to 32768; the **device** cap is enforced at create time. | Reduce math/unroll, raise the profile, or gate on `MaxPixelShader30InstructionSlots` and provide a fallback |
| **X5609** | Backend: "Compiled shader code uses too many instruction slots (N). Max allowed by the target (…) is M." | Total slots exceed the target (ps_2_0: 96) | Same as X5608 |
| **X3511** | `ERR_CANT_UNROLL` - loop cannot unroll / does not terminate in a timely manner / too large | Usually follows X3553 or X3550 | Fix the cause; use `tex2Dlod`, or `[unroll(n)]` only if the count is small and known |
| **X3570** | `WAR_GRADIENT_MUST_UNROLL` - gradient in a loop with varying iteration | Same class as X3553, without `break` | `tex2Dlod`/`texldd` |
| **X3571** | `pow(f, e)` will not work for negative `f` | `pow` with a possibly negative base (`TonemapPass.hlsl:71`, `SkinEnhance.hlsl:74`, `SMAA_Temporal.hlsl:127`, `ModernColorFilterPS.hlsl:20`) | `pow(abs(f), e)` or branch on the sign |
| **X4008** | Floating-point division by zero | Literal/known-zero denominator (`HairEnhance.hlsl:58`) | Guard the denominator with a small epsilon |
| **X3081** | Comma expression where an initializer list was intended | `return a, b;` style code (`ps2BuildingWindVS.hlsl:43`) | Return a single constructed value |

**Policy suggestion:** treat X3553, X3550, X3511, X4500, X5608 and X5609 as
errors; triage X3206/X3078/X3571/X4008/X3081 individually. A silent unroll is
the dangerous case: it can double the slot count without failing compilation.

---

## 4. Counting slots and budgeting

### How to count

```bash
fxc -nologo -T ps_3_0 -E main -Fc out.asm shaders/ps/MyShader.hlsl
# read the last comment line:
# // approximately 237 instruction slots used (13 texture, 224 arithmetic)
```

Use the exact profile/entry the build uses (`tools/fast_build.py:314-315` and
the multi-entry list at `386-407`). The `def c#` constant definitions in the
listing are data, not executable instructions; the trailing "approximately N
instruction slots" is FXC's slot estimate.

### The two ceilings

- **Guaranteed floor: 512.** Every ps_3_0/vs_3_0 device supports it.
- **Device ceiling: `caps.MaxPixelShader30InstructionSlots` /
  `MaxVertexShader30InstructionSlots`**, 512..32768. Query it once at startup
  (already done in `pipelinecommon.cpp:750-765`) and gate optional effects.

### Suggested budget tiers

| Tier | Slots | Meaning |
|---|---|---|
| Portable | ≤ 512 | Runs on every SM3 device |
| Mid | 513-1024 | Needs a caps check; provide an off/fallback path |
| High | > 1024 | Only on high-cap devices; must be optional |

The current largest shader (`VehiclePBR_Modern`, 1014) sits at the top of the
mid tier. There is no current shader above 1024, but the margin to the next
effect is small.

Also watch the other banks: the PS snapshot peaks at `c130` (of 223), `s9` (of
15) and `r24` (of 31). Slots are the binding limit today; constants and
samplers are not.

### Dynamic execution

Static slots do not bound a loop's executed instructions. `MaxPShaderInstructionsExecuted`
is at least 65536 and `MaxVShaderInstructionsExecuted` at least 0xFFFF. A tight
static loop with many iterations can still be a performance problem even when
it fits in slots.

---

## 5. Repo evidence and stale bookkeeping

`src/render/pipelinecommon.cpp:743-765` logs the device cap once and lists
"known-large" shaders. The list at lines 755-757 is **stale** relative to the
current shaders:

| Shader | Listed in pipelinecommon.cpp | Measured 2026-12-20 | Delta |
|---|---:|---:|---:|
| `SSAO_Temporal` | 1247 | **237** | -1010 |
| `VehiclePBR_Modern` (`main`) | 1199 | **1014** | -185 |
| `BuildingPBRPS` (`main_building`) | 1110 | **760** | -350 |
| `SSAO` | 1099 | **209** | -890 |
| `Rubber_Vehicle_Modern` | 657 | **558** | -99 |
| `DynamicSky` | 613 | **364** | -249 |
| `SSS_Blur` | 592 | **338** | -254 |

Shaders that exceed 512 but are **not** in the list:

| Shader | Measured |
|---|---:|
| `SSAO_ps20` (compiled as ps_3_0 by the build) | 967 |
| `IBL_SkyCloud` | 862 |
| `Water_V` | 606 |
| `Water_IV` | 585 |
| `Water_Parallax` | 584 |
| `SMAA_BlendWeight` | 454 |
| `CarPaint_Reflections` | 442 |
| `SSAO_VertexDepth` | 401 |

The deployed log on this machine reports
`MaxPixelShader30InstructionSlots=32768` and no `makePS` create failures
(`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, 03:56:47). That is exactly why
the 512-slot case needs deliberate testing: it can never reproduce on a
32768-slot box.

Consequences:

- The warning threshold `caps.MaxPixelShader30InstructionSlots < 1247`
  (`pipelinecommon.cpp:758`) is higher than the largest current shader (1014)
  and is based on a stale maximum. It over-warns on 1024-slot devices and
  under-warns if a shader later grows past 1247.
- `makePS` logs a create failure and leaves the handle NULL
  (`pipelinecommon.cpp:780-783`); every caller must handle a NULL shader.
- VS is not the problem: the largest measured vertex shader is
  `xboxBuildingWindVS` at **87 slots**.

**Older numbers:** `SSAO_Temporal 1363` (reduced to 237), `VehiclePBR 1245`
and `SSAO 1236` have been quoted in earlier notes. They are not reproducible in
this checkout; `pipelinecommon.cpp:756-760` currently says `SSAO_Temporal 1247`,
`VehiclePBR_Modern 1199`, `BuildingPBRPS 1110`, `SSAO 1099`, `Rubber 657`,
`DynamicSky 613`, `SSS_Blur 592`. They may come from an earlier revision or
another worktree - do not gate on them.

**Counts drift:** `SSS_Blur` measured 571 slots at 05:08 and 338 at 05:12 while
another lane edited the file. Re-measure after every shader change; do not
copy numbers from this table into code without recompiling.

---

## 6. Review checklist for a new shader

- [ ] Compiles with the repo's exact profile and entry point
      (`ps_3_0`/`vs_3_0`, `main` or a multi-entry name).
- [ ] No X3553 / X3550 / X3511 / X4500 / X5608 / X5609 warnings; X3206/X3078
      reviewed and explained.
- [ ] Slot count measured with `fxc -Fc`; tier recorded (≤512, 513-1024, >1024).
- [ ] If >512: a caps check against `MaxPixelShader30InstructionSlots`, plus an
      off/fallback path, plus NULL-handle handling.
- [ ] Loops have compile-time bounds; `[loop]` is used where the loop must stay
      rolled; no implicit-gradient sample in varying flow control.
- [ ] No `oC#`/`oDepth` writes inside dynamic flow control or predication.
- [ ] Samplers: ≤16 (PS) / ≤4 (VS); no duplicate `register(sN)` across live
      branches; each sampler has a `dcl`.
- [ ] Constants ≤224 (PS) / ≤256 (VS); temps ≤32; no spills in the listing.
- [ ] MRT: ≤4 outputs, contiguous `oC0..oCn`, same size/bit depth; blending
      queried for each surface.
- [ ] VS texture fetch (if any): `texldl` only, `D3DUSAGE_QUERY_VERTEXTEXTURE`
      checked, point filtering assumed.
- [ ] Depth/INTZ access: `CheckDeviceFormat` first, no simultaneous sampler +
      depth-stencil binding, MSAA/stencil guards respected.
- [ ] Float RT/sRGB: format support queried or creation failure handled.
- [ ] `half` not used for precision-sensitive math.
- [ ] `vPos`/`vFace` declared with valid masks; `vFace` only in
      `setp`/`if`/`break`.
- [ ] Dynamic branches are worth their cost (flattening can execute both
      sides); prefer constants/branchless masks for short divergences.
- [ ] If the shader is large, update the known-large list and threshold in
      `pipelinecommon.cpp` (or better, generate the list from measured counts).

---

## 7. Quick limits cheat sheet

```
ps_3_0: 512..32768 slots | c0-c223 | i0-i15 | b0-b15 | r0-r31 | s0-s15
        v0-v9 + vPos + vFace | oC0-oC3 + oDepth | loop/rep 4 | call 4 | dynamic 24
vs_3_0: 512..32768 slots | c0-c255 | i0-i15 | b0-b15 | r0-r31 | s0-s3 (VTF)
        v0-v15 | o0-o11 | loop/rep 4 | call 4 | dynamic 24
both:   predication yes | derivatives PS only | half == float
D3D9:   MRT max 4 | depth formats D16/D24X8/D24S8/D32/... | INTZ = FourCC + CheckDeviceFormat
```

---

## 8. References

Official Microsoft Learn pages used above:

- [ps_3_0](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-3-0)
- [vs_3_0](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-vs-3-0)
- [ps_3_0 Registers](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-registers-ps-3-0)
- [vs_3_0 Registers](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-vs-registers-vs-3-0)
- [Flow Control Limitations (PS)](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-instructions-flow-control)
- [Flow Control Nesting Limits (VS)](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-vs-instructions-flow-control)
- [Vertex Textures in vs_3_0](https://learn.microsoft.com/en-us/windows/win32/direct3d9/vertex-textures-in-vs-3-0)
- [D3DCAPS9](https://learn.microsoft.com/en-us/windows/win32/api/d3d9caps/ns-d3d9caps-d3dcaps9)
- [D3DPSHADERCAPS2_0](https://learn.microsoft.com/en-us/windows/win32/api/d3d9caps/ns-d3d9caps-d3dpshadercaps2_0)
- [D3DVSHADERCAPS2_0](https://learn.microsoft.com/en-us/windows/win32/api/d3d9caps/ns-d3d9caps-d3dvshadercaps2_0)
- [D3DFORMAT](https://learn.microsoft.com/en-us/windows/win32/direct3d9/d3dformat)
- [D3DUSAGE_QUERY](https://learn.microsoft.com/en-us/windows/win32/direct3d9/d3dusage-query)
- [IDirect3D9::CheckDeviceFormat](https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3d9-checkdeviceformat)
- [IDirect3D9::CheckDepthStencilMatch](https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3d9-checkdepthstencilmatch)
- [Multiple Render Targets (Direct3D 9)](https://learn.microsoft.com/en-us/windows/win32/direct3d9/multiple-render-targets)
- [Output Color Register](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-registers-output-color)
- [Scalar data types (half)](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx-graphics-hlsl-scalar)
- [HLSL errors and warnings (CompErrors.h)](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/hlsl-errors-and-warnings)

Repo references:

- `src/render/pipelinecommon.cpp:743-787` - cap logging, known-large list, `makePS` failure path
- `tools/fast_build.py:314-315`, `356`, `386-407` - FXC invocation, profiles, entries
- `shaders/ps/GodRays.hlsl:56-63` - X3553 workaround (constant bound, `[loop]`, branchless mask)
- `shaders/ps/SSAO_ps20.hlsl:87,92` / `shaders/ps/SSAO_VertexDepth.hlsl:84,89` - X3550/X3078 examples
- `src/render/depthhook.cpp:121-126`, `320-337` - INTZ format query and MSAA/stencil guards
- `src/render/postfx.cpp:3918-3928` - float render-target fallback
