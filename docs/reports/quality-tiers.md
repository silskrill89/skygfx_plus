# Quality Tiers - `quality.hlsli` and its consumers

Status: the tier system exists as pure compile-time macros
(`shaders/include/quality.hlsli`) and is consumed by 8 shader files. This report
audits the tier table, every `SFX_*` consumer, and what is still off the system.
Slot/instruction deltas are the ones recorded in `docs/plans/upgrade-ladder.md`
status notes - they are quoted, not re-measured here.

Source of truth for the macro definitions: `shaders/include/quality.hlsli:75-185`.

---

## 0. How a tier resolves

| Knob | Where | Behaviour |
|---|---|---|
| `SKYGFX_QUALITY` | `quality.hlsli:85-87` | Selected tier; defaults to `SKYGFX_QUALITY_HIGH` (2). Override with `/DSKYGFX_QUALITY=<0..3>`. |
| `SFX_<name>` | `quality.hlsli:93-125`, `:141-183` | Each `#ifndef`-guarded; a build can force one feature with `/DSFX_<name>=0|1`. |
| `RAGE_LIGHTING_QUALITY` | `RageLighting.hlsl:67-69` | Legacy alias for the tier; if a build sets it, it wins over `SKYGFX_QUALITY` for the `SFX_LIGHT_*` switches (`quality.hlsli:132-138`). |
| `RAGE_LIGHT_*` | `RageLighting.hlsl:85-99` | Per-feature override; precedence is explicit `SFX_LIGHT_*` > explicit `RAGE_LIGHT_*` > tier (`quality.hlsli:63`, `:128-131`). |

Finding: the tier is build-time only. `SKYGFX_QUALITY`/`SFX_` have **no** consumer
in `src/` or `tools/` (`grep` over both trees returns nothing), so today every
build gets the HIGH default and no INI key or `fast_build.py` flag can change it.

---

## 1. The tier table

Tier constants: LOW 0, MEDIUM 1, HIGH 2, ULTRA 3 (`quality.hlsli:79-82`).

| Tier | Value | `SFX_*` macros ON at this tier (cumulative) |
|---|---|---|
| LOW | 0 | `SFX_LIGHT_BACKLIGHTING` only (it has no tier gate, `quality.hlsli:176-183`) |
| MEDIUM | 1 | + `SFX_SSS`, `SFX_ENV_REFLECTION`, `SFX_SOFT_CUTOUT`, `SFX_LIGHT_SPECULAR`, `SFX_LIGHT_SPOT`, `SFX_LIGHT_CULL_PLANE` |
| HIGH | 2 | + `SFX_CLUSTER_LIGHTS`, `SFX_MULTI_WAVE`, `SFX_PAINT_RAMP`, `SFX_LIGHT_CLOUD_SHADOW` |
| ULTRA | 3 | + `SFX_CLEARCOAT` |

Each macro is exactly `SKYGFX_QUALITY >= <threshold>` (or, for the light switches,
`SFX_LIGHT_TIER >= <threshold>`), so after preprocessing every value is the
integer 0 or 1 and is valid in both `#if SFX_X` and HLSL arithmetic
(`quality.hlsli:17-18`).

---

## 2. Consumer map

Every `#if SFX_*` gate in the tree, with the include line that brings the macro in.
"Not wired" rows are consumers named in `quality.hlsli`'s header comment that do
**not** actually reference any `SFX_*` macro (verified by grep).

| Macro (threshold) | Consumers (`file:line`) | What they gate | Measured slot delta |
|---|---|---|---|
| `SFX_SSS` (MEDIUM) | `shaders/ps/SSS_Blur.hlsl:38` include, `:130` gate | 9-weight separable blur kernel + skin profile | 341 -> 93 instructions at LOW, 38 -> 6 `texld` (`upgrade-ladder.md:157`) |
| | `shaders/ps/Water_Parallax.hlsl:139` include, `:725` gate | SSS crest scatter (`WaterSSS`) | not recorded |
| `SFX_ENV_REFLECTION` (MEDIUM) | `shaders/ps/CarPaint_Reflections.hlsl:28` include, `:180`, `:216` gates | env-map sample, screen-space/spherical-UV lookup, Fresnel composite | not recorded |
| | `shaders/ps/VehiclePBR_Modern.hlsl:21` include, `:558`, `:1060`, `:1146` gates | env/IBL composite for vehicle and building entry points | part of `main` 293 slots at LOW vs 1032 at HIGH (`upgrade-ladder.md:221`) |
| | `shaders/ps/VehiclePaint_GTAIV.hlsl:18` include, `:111` gate | `reflVec`/spherical-UV lookup + env sample | GTA IV entry 58/109/118 instructions per tier (`upgrade-ladder.md:222`) |
| `SFX_SOFT_CUTOUT` (MEDIUM) | `shaders/ps/TreeAlpha.hlsl:156` include, `:217` gate | stippled alpha band (`kCutoutBandLo`/`kCutoutBandHi`) instead of a hard alpha test | LOW equals the old hard clip exactly (`upgrade-ladder.md:219`) |
| `SFX_CLUSTER_LIGHTS` (HIGH) | `shaders/ps/VehiclePBR_Modern.hlsl:291` gate (`ClusterResolve2` defined at `:292`), `:715`, `:998`, `:1181` call sites | tile resolve + nearest-light loop for four entry points | part of `main` 293 vs 1032 (`upgrade-ladder.md:221`) |
| `SFX_MULTI_WAVE` (HIGH) | `shaders/vs/Water_VS.hlsl:55` include, `:128` gate | second crossed Gerstner wave (34 m primary + 17 m crossed) | first wave identical; flat identity exact (`upgrade-ladder.md:220`) |
| `SFX_PAINT_RAMP` (HIGH) | none | reserved: `quality.hlsli:42-44` says no dedicated ramp lookup exists yet; R-09 would own it | n/a |
| `SFX_CLEARCOAT` (ULTRA) | `shaders/ps/VehiclePaint_GTAIV.hlsl:90` gate | second specular lobe (`spec2Params.z = clearCoatStrength`, `quality.hlsli:45-46`) | same GTA IV 58/109/118 measure (`upgrade-ladder.md:222`) |
| `SFX_LIGHT_SPECULAR` (MEDIUM) | `shaders/include/gta5/RageLighting.hlsl:511` (`RAGE_ShadePointLight`), `:537` (`RAGE_ShadeDirectionalLight`) | Blinn-Phong lobe in the punctual paths | instruction-identical at the default tier: 133 instructions across 5 harness cases (`upgrade-ladder.md:218`) |
| `SFX_LIGHT_SPOT` (MEDIUM) | `RageLighting.hlsl:189` (`RAGE_SpotAttenuation`) | spot cone/angular falloff term | covered by the same 133-instruction harness |
| `SFX_LIGHT_CULL_PLANE` (MEDIUM) | `RageLighting.hlsl:171` (`RAGE_PointAttenuation`), `:192` (`RAGE_SpotAttenuation`) | cull-plane reject | covered by the same harness |
| `SFX_LIGHT_CLOUD_SHADOW` (HIGH) | `RageLighting.hlsl:449` (`RAGE_ShadowTerm`) | cloud-shadow multiply inside the shadow term | covered by the same harness |
| `SFX_LIGHT_BACKLIGHTING` (always) | `RageLighting.hlsl:531` (`RAGE_ShadeDirectionalLight`) | back-face flip (`RAGE_BackLightingSign`) | covered by the same harness |

Consumers of `quality.hlsli` that include it but do not gate anything on it:
none - every include line above has a matching `#if` in the same file.

---

## 3. What is NOT yet on the tier system

### 3.1 Documented consumers that never reference `SFX_*`

These are named as consumers in `quality.hlsli`'s header table but grep finds no
`SFX_` macro and no `quality.hlsli` include in them (directly or through their
includes).

| Entry | Evidence | Claimed role |
|---|---|---|
| `shaders/ps/SkinSSS.hlsl` | includes only `PBR_Common.hlsl` (`:23`); `PBR_Common` pulls `microfacet/env/noise_cloud/rage_helpers` - none include `quality.hlsli` | `SFX_SSS` consumer (`quality.hlsli:29`) |
| `shaders/vs/ps2BuildingSSSVS.hlsl` | no `#include` at all | `SFX_SSS` consumer (`quality.hlsli:30`) |
| `shaders/include/env.hlsli` (`PBR_EnvComposite`, `:139`) | no `SFX_` reference; `PBR_Common.hlsl:9` still names it | `SFX_ENV_REFLECTION` owner (`quality.hlsli:34-35`) |
| `shaders/include/VegBend.hlsl` | no includes, no `SFX_` reference | `SFX_MULTI_WAVE` consumer for wave sums (`quality.hlsli:41`) |
| `src/render/forwardplus.cpp` | no `SKYGFX_QUALITY`/`SFX_` reference | `SFX_CLUSTER_LIGHTS` CPU side (`quality.hlsli:39`) |

### 3.2 A shader with its own hardcoded quality switch

| Entry | Evidence | What it gates |
|---|---|---|
| `shaders/ps/gta5/VehiclePBR_GTA5.hlsl` | `GTA5_QUALITY` defined at `:106-107` (1 = high, 0 = low) | light count 6 vs 2 (`:115-119`); sky-spec probe vs shared probe (`:390-394`); second specular layer (`:451-460`) |
| same file | `GTA5_ENV_DUALPARABOLOID` at `:111-112`, gate `:255` | dual-paraboloid env atlas vs perspective env render |

`GTA5_QUALITY` duplicates the tier concept with a different vocabulary and is not
reachable from `SKYGFX_QUALITY`.

### 3.3 Count

**6 entries off the tier system**: 5 documented-but-unwired consumers (§3.1) + 1
shader with a local quality switch (§3.2). Separately, `SFX_PAINT_RAMP` is a
tiered macro with **0** consumers (reserved).

---

## 4. Recommended next migrations

1. **Reconcile `quality.hlsli`'s header table with reality (doc-only).** Six of
   its listed consumers do not reference a single `SFX_` macro. Either wire them
   (below) or mark them "planned" so the file stops claiming coverage it lacks.
2. **Gate `PBR_EnvComposite` once** (`env.hlsli:139`) on `SFX_ENV_REFLECTION`.
   It is the documented owner of the env/IBL composite, yet the callers
   (`VehiclePBR_Modern.hlsl:558`, `:1060`, `:1146`, `CarPaint_Reflections.hlsl:180`,
   `:216`) each gate themselves. One gate in the composite removes the duplication.
3. **Finish CE-16's documented scope**: add `quality.hlsli` to `SkinSSS.hlsl` and
   `ps2BuildingSSSVS.hlsl` and gate their SSS terms on `SFX_SSS`, matching
   `SSS_Blur.hlsl:130` and `Water_Parallax.hlsl:725`.
4. **Gate `VegBend.hlsl` wave sums** on `SFX_MULTI_WAVE`, matching
   `Water_VS.hlsl:128`.
5. **Make the tier reach C++** (INI key or a generated constant) so
   `forwardplus.cpp` can honour `SFX_CLUSTER_LIGHTS`; today the CPU culler always
   runs the full path while the GPU side can compile the resolver out.
6. **Retire `GTA5_QUALITY`** in `VehiclePBR_GTA5.hlsl` by mapping its three gates
   to `SFX_LIGHT_SPECULAR` (`:451`), `SFX_ENV_REFLECTION` (`:390`) and a named
   light-count macro (`:115-119`).
7. **Resolve `SFX_PAINT_RAMP`**: implement the ramp lookup (R-09) or drop it from
   the tier table until it exists.
8. **Build plumbing**: pass `/DSKYGFX_QUALITY` from `tools/fast_build.py` so a
   LOW or ULTRA build is actually producible; currently nothing sets it and the
   HIGH default is the only reachable tier.

---

## 5. Cross-check against `docs/plans/upgrade-ladder.md`

| Ladder row/note | Ladder says | This audit |
|---|---|---|
| CE-08 (`:80`, `:156`) | DONE: `quality.hlsli` created with tiers + `SFX_*`; target also `tools/fast_build.py` | File exists as described; `fast_build.py` has no tier or slot-budget reference (`grep`), so the build half of CE-08 is not present. |
| CE-16 (`:88`, `:157`) | DONE: `SSS_Blur` + water crest gated; 341 -> 93 instructions, 38 -> 6 `texld` | Gates confirmed at `SSS_Blur.hlsl:130` and `Water_Parallax.hlsl:725`; delta quoted. `SkinSSS`/`ps2BuildingSSSVS` remain ungated. |
| Quality-tier note, `RageLighting` (`:218`) | instruction-identical at default tier (133 across 5 cases) | Consumers confirmed (`RageLighting.hlsl:171,189,192,449,511,531,537`); no re-measure. |
| Quality-tier note, `TreeAlpha` (`:219`) | LOW equals old hard clip | Gate confirmed at `TreeAlpha.hlsl:217`; no re-measure. |
| Quality-tier note, `Water_VS` (`:220`) | first wave identical, flat identity exact | Gate confirmed at `Water_VS.hlsl:128`; no re-measure. |
| Quality-tier note, `VehiclePBR_Modern` (`:221`) | all 7 entry points identical; LOW `main` 293 slots vs 1032 at HIGH | Gates confirmed at `:291,558,715,998,1060,1146,1181`; delta quoted. |
| Quality-tier note, CarPaint/GTA IV (`:222`) | env/clearcoat gates; GTA IV entry 58/109/118 instructions per tier | Gates confirmed (`CarPaint_Reflections.hlsl:180,216`; `VehiclePaint_GTAIV.hlsl:90,111`); delta quoted. |
| `SFX_CLUSTER_LIGHTS` consumer `forwardplus.cpp` (`quality.hlsli:39`) | - | No matching row; the CPU side is not wired. |

---

Fix type: docs | Duration: 2026-12-21T21:10:38Z-2026-12-21T21:11:16Z | Files: docs/reports/quality-tiers.md
