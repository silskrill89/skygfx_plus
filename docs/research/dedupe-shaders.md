# Dedupe / Refactor: Tonemap + PBR shared shader code

- **Date (UTC):** 2026-12-26T00:29Z – 2026-12-26T00:50Z
- **Lane:** dedupe-shaders
- **Write scope used:** `shaders/include/Tonemap.hlsli` (new), `shaders/ps/TonemapPass.hlsl`,
  `shaders/ps/TonemapLUT.hlsl`, `shaders/include/PBR_Common.hlsl`,
  `shaders/include/env.hlsli` (audited, unchanged), this report.
- **Note:** the task named `shaders/include/PBR_Common.hlsli`; the file on disk is
  `shaders/include/PBR_Common.hlsl` — edited that (only PBR_Common in `shaders/include/`).
- **Target profile:** ps_3_0 (FXC Jun 2010 SDK), register/sampler contracts untouched.

## 1. Duplicates found (audit)

### A. `TonemapPass.hlsl` ↔ `TonemapLUT.hlsl` — 11 duplicated constructs

| # | Construct | Verdict |
|---|-----------|---------|
| 1 | `DitherThreshold(float2)` (R2 lattice constants) | byte-identical |
| 2 | `FilmicTonemap(x, toe)` (Hable + `clamp(toe,0.18,0.55)` guard) | body identical (comments differed) |
| 3 | `RageTonemap(x)` (A..W, `max(den,1e-5)`, `saturate`) | byte-identical body |
| 4 | `LinearToSRGB(c)` (exact OETF, `saturate` NaN guard) | byte-identical body |
| 5 | `SoftKnee(x)` (`min(x, 1+0.4505612*log2(max(x,1)))`) | byte-identical |
| 6 | `PostGrade(c, luma)` (reads `gradeParams` c6) | body identical |
| 7 | `FilmicGrading(c)` | body identical |
| 8 | `PivotCurve(c, dither)` (reads `curveParams` c8) | body identical |
| 9 | `#define TONEMAP_OUTPUT_DITHER 1` + dither derivation comment | duplicated knob |
| 10 | `struct PS_INPUT` | byte-identical |
| 11 | auto-exposure + `max(abs(e),1e-4)` guard block in both `main()`s | logic identical |
| 12 | black-lift expression (`c*(1-k)+k`) | 1-line expression, **left inline** (not a function; note only) |

The old "PARITY CONTRACT" was comment-only hand-mirroring and had already drifted once
(the 1-LSB dither was missing from TonemapLUT until patched).

### B. `PBR_Common.hlsl` — internal duplication

- `v * rsqrt(max(dot(v, v), 1e-14))` (zero/NaN-safe unit scale, `len2 ≥ 1e-14 ⇔ len ≥ 1e-7`)
  appeared **twice**, byte-identical including epsilon: end of `PBR_EdgeSmoothNormal` and
  end of `PBR_ApplyNormalMapEdge`. Used by `VehiclePBR_Modern` edge-normal path.

### C. `env.hlsli` — audited, nothing truly identical (no change)

| Candidate | Why NOT merged |
|---|---|
| `PBR_ReflectionFresnel` vs `microfacet.hlsli SchlickFresnelScalar` | near-dup, but not value-identical: Schlick's extra `saturate()` on the base turns a NaN input into `f0s` where the current code propagates NaN→black, and it skips `saturate(f0)`. Merging would change NaN-output values (and `microfacet.hlsli` is outside write scope). |
| `SphereEnvMapUV` vs `PBR_ReflectionUV` | different algorithms (sphere-map vs perspective + back-face fold) |
| `GetEnvmapFresnel` vs `PBR_ReflectionFresnel` | roughness-damped CryEngine curve vs plain Schlick — different functions, not copies |
| normalize guards in `ComputeSunContribution`/`PBR_ReflectionUV` vs `rage_helpers.hlsli` | different epsilons (1e-6 vs 1e-12) and different fallback vectors — not identical |

Cross-file duplication of reflection-UV/Fresnel math inside `Glass_Vehicle.hlsl` /
`VehiclePBR_Modern.hlsl` is out of scope (consumer files); `env.hlsli` already holds the
single-source helpers plus the "migrate one term at a time" note.

### D. Noted, out of scope

`LinearToSRGB` also exists in `colorSpace.hlsl` (gated `pow(1/2.2)`) and `CommonMath.hlsl`
(plain `pow(1/2.2)`) — different bodies/semantics from the tonemap exact OETF, files not
in write scope; name collision only, no safe merge.

## 2. What was merged

### NEW `shaders/include/Tonemap.hlsli` (391 lines)

Single source of truth for both tonemap entries, modelled on `TemporalCommon.hlsli`
design rules (no register declarations; helpers take inputs explicitly):

- `TONEMAP_OUTPUT_DITHER` (default 1, `#ifndef` — per-shader override still possible by
  defining it before the `#include`), `DitherThreshold`, `PS_INPUT`,
  `FilmicTonemap`, `RageTonemap`, `LinearToSRGB`, `PostGrade(c, luma, float4 gradeParams)`,
  `SoftKnee`, `FilmicGrading`, `PivotCurve(c, dither, float4 curveParams)`,
  `Tonemap_UnifiedExposure(float4 tonemapParams, float4 blackLiftParams, sampler2D lumTex)`
  → `float2(exposure, sceneLuma)` with the `max(abs(e),1e-4)` guard inside.
- All original comments (Hable/RAGE/sRGB/dither/guard derivations, NaN and division
  guards, `clamp(toe,0.18,0.55)`, `max(den,1e-5)`, `saturate` NaN guards) moved verbatim.
- Sampler param precedent: `PBR_ApplyNormalMapEdge` already takes `sampler2D`.

### `shaders/ps/TonemapPass.hlsl` 450 → 143 lines

Keeps: header/register contract (s0/s1, c5-c8), `main()` order, black lift, operator
selector, dither application. Adds `#include "../include/Tonemap.hlsli"`.
Call sites gain one argument: `PostGrade(..., gradeParams)`, `PivotCurve(..., curveParams)`,
exposure block → `Tonemap_UnifiedExposure(...)`.

### `shaders/ps/TonemapLUT.hlsl` 430 → 263 lines

Keeps: register contract (+ c9), operators 1-5 (`OpAces13/20/Agx/Frostbite/Gt7`),
`ApplyOperator`, `main()`. PARITY CONTRACT header rewritten: parity is now by construction.
Stale `TonemapPass.hlsl:NNN` line refs removed/reworded.

### `shaders/include/PBR_Common.hlsl` 116 → 129 lines

New `PBR_SafeUnit(v) = v * rsqrt(max(dot(v,v), 1e-14))`; both edge helpers now call it.
Guard expression existed twice → once (net +11 lines are the helper's contract comment).

## 3. fxc proof (`fxc /T ps_3_0 /E main /Fc <tmp.asm>`, Jun 2010 SDK)

Slots = executed instructions in the /Fc listing (excludes `def`/`dcl`/directives), the
project's own convention (reconciles with TonemapPass header's 127→131 dither history).

### Tonemap entries — before vs after (after = final state)

| Entry | Before instr/dcl | After instr/dcl | asm diff |
|---|---|---|---|
| `TonemapPass.hlsl [main]` | 131 / 3 | **131 / 3** | **byte-identical** — only the self-referential `// see <path>` line; verified after phase 1 (functions), phase 2 (exposure) and final comment edits |
| `TonemapLUT.hlsl [main]` | 260 / 3 | **260 / 3** | **byte-identical** — same, path line only |

No slot delta, no mnemonic delta, no register delta on either entry.

### PBR_Common consumers — isolated A/B (copied tree; only `PBR_Common.hlsl` swapped
between `PBR_SafeUnit` version and the exact pre-edit original)

| Entry | With helper | Original | Result |
|---|---|---|---|
| `VehiclePBR_Modern [main]` (calls edge fns) | 1042 instr | 1042 | raw asm **identical** |
| `VehiclePBR_Modern [main_building]` (calls edge fns) | 833 instr / 12 dcl | 833 / 12 | **constant-table permutation only**: def multiset equal and instruction streams equal after substituting each `cN` with its `def` values (every `cN` operand resolves to the same value); slots unchanged |
| `Glass_Vehicle [main]` | 125 instr | 125 | raw asm **identical** |
| `Rubber_Vehicle`, `IBL_SkyCloud`, `CarPaint_Reflections`, `SkinSSS [main]` | — | — | raw asm **identical** (tree before/after bracketing the edit) |

The `main_building` renumbering is an FXC codegen artifact of the extra inline boundary
(same ops, same values, c-registers renamed) — proven value-identical by normalization.

**Concurrent-lane caveat:** another lane edited `Glass_Vehicle.hlsl` (00:39Z) and
`VehiclePBR_Modern.hlsl` (00:40Z) during this audit, which polluted the first
tree-level before/after diffs for those two files; the isolated A/B above (single
snapshot, only `PBR_Common.hlsl` toggled) is the authoritative proof.

## 4. Validation runs

| Command | Result |
|---|---|
| `tasklist gta_sa` (pre-build) | no game running |
| `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (2.51s), EXIT=0 |
| `python tools/fast_build.py --fastest` (attempt 1/5) | EXIT=**0**, no locks, no retries needed: shaders 96 up-to-date / 0 failed (CSOs already rebuilt from current content by a concurrent lane's build at 00:38–00:41Z; content-fingerprint cache), MSBuild Release\|Win32 incremental OK (2.78s), deploy post-build, **0 errors** |
| ASI after build | `E:\games\gtasa_skygfx_plus\skygfx.asi` — **2,716,672 bytes**, mtime **2026-12-26 00:46:42 UTC** (byte size unchanged vs pre-build) |
| Deployed-CSO cross-check | fresh `fxc` of final `TonemapPass.hlsl`/`TonemapLUT.hlsl` → `/Fo` **byte-identical** to `resources/cso/TonemapPass.cso` and `TonemapLUT.cso` (so the embedded ASI carries this refactor) |

## 5. Files

| File | Change |
|---|---|
| `shaders/include/Tonemap.hlsli` | **NEW** — 8 shared functions + dither macro + `PS_INPUT` + unified-exposure stage |
| `shaders/ps/TonemapPass.hlsl` | −307 lines; consumes the include; `main()` semantics unchanged |
| `shaders/ps/TonemapLUT.hlsl` | −167 lines; consumes the include; operators/contract unchanged |
| `shaders/include/PBR_Common.hlsl` | `PBR_SafeUnit` dedupe of the duplicated `1e-14` unit guard |
| `shaders/include/env.hlsli` | audited, **no change** (no truly-identical duplicates) |
| `docs/research/dedupe-shaders.md` | this report |
