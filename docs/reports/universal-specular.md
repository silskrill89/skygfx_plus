# Universal specular system (lane: design + phased implementation)

Date: 2026-12-31. Scope: make the vehicle specular system (GGX lobe set + spec washout
envelope + chrome F0 floor) the ONE direct-specular code path shared by every modern
consumer — building PBR first, then glass/rubber/carpaint. No INI/`E:\games` writes, no
build/taskkill (game may be running; logs read-only). Shader edits only
(`shaders/include/`, `shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/ps/Glass_Vehicle.hlsl`);
no `src/` edits were needed (see §5 — the upload contract already carries every constant
the port reads).

---

## 0. Answer first

| Question | Answer |
|---|---|
| Where is the vehicle spec system? | `shaders/ps/VehiclePBR_Modern.hlsl` `main()`: `SpecGGX_LH` + `ClearcoatSpec` lobes (:443-454), spec washout envelope `specEnvScale = max(ambScale, 0.15)` (:704-705, applied :1045), chrome F0 floor (:611). Receipts: `docs/reports/vehicle-reflection-sync.md`. |
| Where is building spec? | **Same file** — `BuildingPBRPS.cso` compiles from entry `main_building` (`tools/fast_build.py:435`). There is no `BuildingPBR*.hlsl`. Both pipelines are already one TU; the divergence is *inside* it. |
| Biggest finding | The two entries already share `SpecGGX_*`/`ClearcoatSpec`/`ClusterDiffuse`/`BurleyDiffuse` helpers — but building calls a **different F variant** (`SpecGGX_F`, plain Schlick) and **never got the spec washout fix** (`specEnvScale`), and its uploaded `clearcoat` (c22_3) is **dead** — read by nobody. |
| What phase 1 delivers | `shaders/include/SpecCommon.hlsl` hosts the lobe set; `VehiclePBR_Modern.hlsl` includes it. **6/7 entries byte-identical (SHA-256); `main()` = same instruction stream with FXC's immediate c-registers packed in a different order — canonicalized-disassembly proof of value-identity (§6 R1).** |
| What phase 2 delivers | `main_building` on the shared path: LH Fresnel (same as vehicle), `SpecSceneScale` envelope (night/dusk washout fix for buildings), clearcoat lobe off the already-uploaded c22_3. Building CSO changes are intended and itemized (§4). |
| Register layout changes | **NONE.** Every ported term reads constants the building cb already uploads (`pipeUploadPBR` c22/c23, c24 ambient, c20.x) or samplers already bound (s3). No `.cpp` edits. |
| Perf | Phase 1 = zero runtime delta (6/7 CSOs byte-identical; `main()` canonical-identical — same 1135 slots). Phase 2 = **+92 measured static slots** on `main_building` (860→952, clearcoat body branchless, same as vehicle), **0 extra texture fetches** (7→7), −0 dynamic branches; still 183 slots under `main()`'s 1135 high-water mark. The sharing win is source/maintenance + divergence-proofing, not per-pixel ALU (honest breakdown §5). |

---

## 1. Inventory — current spec implementations

Algorithm key: **GGX** = `D_GGX × F × V_SmithCorrelated` (σ = 1−glossiness, squared
internally to α). Quality: vehicle `main()` = newest/fixed (washout + chrome + clearcoat);
everything else = older or divergent.

| # | Consumer (entry / file) | file:line | Algorithm | Key constants | Uniforms read | Quality |
|---|---|---|---|---|---|---|
| 1 | **Vehicle body** `main()` | `VehiclePBR_Modern.hlsl:936-1045` (lobes :443-454) | `SpecGGX_LH` = D×**F_SchlickLH**(LdotH)×V + `ClearcoatSpec`(F0=0.04, σ 0.25 sun/6-light, 0.05 cluster) + RAGE wide lobe `pow(NdotH,15)*0.75` (:967) | σ=1−gloss; `specEnvScale=max(ambScale,0.15)` :704-705→:1045; `chromeParams.y` global mult :1039; layer gate `lB2` :1032; ccStr=`lerp(0.6,c44.x,metal)` :850 | c22 pbrParams, c44 chrome, c24 ambient, c1 fx, c46 layers, c28 sky | **NEWEST/FIXED** (vehicle-reflection-sync.md) |
| 2 | **Building PBR** `main_building` | same file :1290-1327 | `SpecGGX_F` = D×**F_Schlick**(LdotH)×V. **No clearcoat, no specEnvScale, no wide lobe** | σ=roughness (=1−gloss, wet-adjusted :1222) | c22 {gloss, spec, **clearcoat DEAD**, subsurface DEAD}, c24 ambient, c20.x, s3 | **OLDER — 3 parity gaps** (§3 D1-D3) |
| 3 | Vehicle glass `main` | `Glass_Vehicle.hlsl:120` (base); **+ new inline lens lobe (other lane, uncommitted, mtime 2027-01-01 12:10 — BEFORE this lane's first write; not edited here)** | base: `ComputeSunContribution` (`env.hlsli:33`) `pow(NdotH,128)*1.5 + …` — not GGX. **New light-path lobe: inline `D_GGX × F_SchlickLH × V_SmithCorrelated`, F0=0.04, σ=lensRough — mathematically `SpecLobe({0.04, lensRough, ·})` written out by hand** (4th copy of the product) | F0=0.04, σ=c22.w lens roughness, ×c5 directCol, ×c23.z lensSpecK | c5, c22.w, c23.z, c1/c12/c28 | newest lens work (other lane); **phase 3a = swap inline triple → `SpecLobe` (verbatim, byte-provable)** — coordination note: file is another lane's active edit |
| 4 | Rubber (standalone) `main` | `Rubber_Vehicle.hlsl:96-118` | inline D×F_Schlick(LdotH)×V — **duplicate of `SpecGGX_F` math** | σ=roughness | — | live (`ownPS` pipeline_shaders.cpp:502); phase 3 = verbatim swap → bit-identical |
| 5 | Rubber (Modern) `main_rubber` | `VehiclePBR_Modern.hlsl:1434-1532` | **no GGX lobe** (wrap diffuse + grazing sky sheen) — by design matte | — | c22/c23 tireParams | keep out of spec path |
| 6 | Car paint reflections | `CarPaint_Reflections.hlsl:164-172` | double GGX lobe, `F_Schlick(VdotH, baseColor)*metallic`, `PowerToRoughness` | per-lobe σ | — | live (`ownPS`:504, makePS 1216); phase 3 candidate (structure differs: metallic scales F) |
| 7 | Ped skin `main` | `SkinSSS.hlsl:93-95` | D×F_Schlick(HdotV)×V | — | — | **PARKED** — `IDR_SKINPBR` commented out (pipeline_shaders.cpp:509) |
| 8 | `main_ps2EnvSpecFx` / `main_specCarFx` / `main_mobileVehicle` / `main_normMapVehicle` | same file :1078-1175 | VS-baked spec colour / env lerp — **no PS-side GGX** | — | — | legacy, keep as-is |
| 9 | Water (4 styles) | `Water_Parallax.hlsl` (c2 specularPower/Intensity) | Blinn-style `pow` specular, no GGX | c2 | c2 | **other lane — READ-ONLY**, phase 4+ candidate |
| 10 | Peds (generic), sprites, corona, grass, trees | — | **no PS GGX anywhere** — `grep D_GGX shaders/` = only rows 1,2,4,6,7 | — | — | nothing to unify yet |
| — | *Shared include already hosting GGX* | `shaders/include/microfacet.hlsli` (F_Schlick, SchlickFresnelScalar, D_GGX, V_SmithCorrelated, F_SchlickLH) pulled by `PBR_Common.hlsl` | — | — | — | **this is the foundation SpecCommon builds on — GGX primitives are already universal; the LOBE products were not** |

Env/reflection side (adjacent, NOT in this phase): `env.hlsli` (`PBR_EnvComposite`,
`PBR_ReflLobeWeight`, `PBR_ReflectionFresnel`) vs the newer in-file `EnvComposite`
(`VehiclePBR_Modern.hlsl:154`, its documented successor) vs building's additive `bldEnv`
block (:1373-1417). Env parity = later phase (§4 phase 3+).

## 2. Shared abstraction — `shaders/include/SpecCommon.hlsl`

Design rules:
- **Pure functions only** — no registers, no samplers, no globals. Including the file
  changes no constant/sampler layout; FXC drops unused functions, so entries that never
  call them compile identically (same rule as `PBR_Common.hlsl`).
- **Math moved verbatim** where byte-identity is required (phase 1): same operand order,
  same literals, same guards.
- Differences are **parameters, not forks**: material inputs ride a small struct; per-lobe
  constants (clearcoat σ 0.25/0.05) stay explicit arguments because the vehicle uses two
  different values inside one entry.

```hlsl
// shaders/include/SpecCommon.hlsl  (include guard: SPEC_COMMON_INCLUDED)
#include "microfacet.hlsli"        // D_GGX / V_SmithCorrelated / F_Schlick(LH)

struct SpecMaterial {
    float3 F0;    // normal-incidence reflectance, chrome floor ALREADY applied
    float  sigma; // 1 - glossiness (D/V square it internally -> alpha = sigma^2)
    float  cc;    // clearcoat weight, 0 = no clearcoat lobe (c44.x path or c22_3)
};

float3 SpecLobe(SpecMaterial m, float NdotH, float NdotV, float NdotL, float LdotH);
    // D_GGX(NdotH, m.sigma) * F_SchlickLH(LdotH, m.F0) * V_SmithCorrelated(...)
    // THE universal direct lobe: vehicle main() and building main_building() both call it.
float3 SpecGGX_F(NdotH, NdotV, NdotL, LdotH, F0, sigma);
    // legacy plain-Schlick variant (building pre-parity). Kept for A/B rollback;
    // no call site after phase 2.
float3 ClearcoatSpec(NdotH, NdotV, NdotL, LdotH, sigma);
    // white dielectric F0=0.04 clearcoat; sigma explicit (0.25 sun/6-light, 0.05 cluster)
float3 SpecMetalF0(float3 F0, float3 texelRGB, float metalW);
    // chrome floor: lerp(F0, F0*max(texelRGB, 0.45), metalW) — vehicle :611 verbatim
float  SpecSceneScale(float ambScale);
    // max(ambScale, 0.15) — THE spec washout envelope (vehicle-reflection-sync.md)
```

Why a struct + flat functions rather than one mega-`SpecDirectLight()`: the vehicle
sun path interleaves the lobe with the RAGE wide-lobe energy split (:965-971) and every
call site multiplies `×NdotL×lightC` in its own association order. Folding
`(base+cc)·NdotL·C` into one helper changes float association → non-identical output.
Granular lobes keep each call site's arithmetic order untouched.

## 3. Parity diffs (vehicle `main` vs `main_building`) — PORT PLAN (documented before edit)

| # | Aspect | vehicle `main` | building `main_building` | Decision |
|---|---|---|---|---|
| D1 | Fresnel F term | `F_SchlickLH` (F90 micro-occlusion, `microfacet.hlsli:49`) | `F_Schlick` plain | **PORT**: building → `SpecLobe` (LH). Bit-identical whenever avg(F0) ≥ 0.0201 (f90 saturates to exactly 1 → `lerp(F0,1,p)` ≡ `F0+(1-F0)p`); every `brdfLibrary` row has specular ≥ 0.02 → ≤ 0.001 abs delta on the 0.02 water rows, only when a dark `specularTint` tint pushes F0 below the floor. Same inputs → same highlight, as required. |
| D2 | Scene-lighting envelope | `specTotal *= specEnvScale` (:1045) — the **spec washout fix** at dusk/night | **absent** — building specular stays at raw `sunContrib` while env/ambient dim → white highlights at night | **PORT**: `SpecSceneScale(max(Luma(ambientColor), Luma(skyFill)))`. `skyFill` = the `SkyElevationSample(N)` fetch `main_building` **already performs** at :1338 — hoisted, not added (0 extra texture fetches; `FiniteSample` first is identity for finite samples and NaN→0 → `SkyHemisphereTint` guard unchanged ⇒ the sky tint stays bit-identical). |
| D3 | Clearcoat lobe | `ClearcoatSpec` × `ccStr` × `lB6` (:946, :987, :1011) | **absent** — yet `pipeUploadPBR` already sends `clearcoat` in c22_3 (`pipelinecommon.cpp:71`, `buildingPipe.cpp:4743`) and **nobody reads it** | **PORT**: `ClearcoatSpec` at the same 3 sites with the same σs (0.25 sun/6-light, 0.05 cluster — vehicle's values), weight `sm.cc = saturate(pbrParams.z)`. Branchless ×cc like vehicle (cc=0 ⇒ adds exactly 0; **no new dynamic branch**). brdfLibrary: most building rows cc=0.0 (no change), wood/floorboards 0.1, `Car Body` 0.9 (vehicle rows don't route here). |
| D4 | RAGE wide 2nd lobe | `pow(NdotH,15)*0.75` gated `chromeParams.w` (:965-971) | absent | **NOT ported** — needs c44 (not uploaded by the building cb; a register change + `buildingPipe.cpp` edit). Vehicle-only tuning knob; out of "same lobe math" scope. |
| D5 | Global spec mult `chromeParams.y` | :1039 | absent | **NOT ported** — same c44 dependency (D4). |
| D6 | Layer gate `lB2` (c46.x) | :1032 | absent (building cb never uploads c46) | **NOT ported** — would need a register change; building has no layer system. |
| D7 | F0 construction | `lerp(specF0 white, paintTint·specF0, specTint)` + chrome floor `SpecMetalF0` | `lerp(reflectance, baseColor·reflectance, specularTint.r)` | **KEEP per-pipe** — material semantics differ (paint hue vs texture tint); the chrome floor function is shared, building passes `metalW = 0` → identity. This is a *material input* difference, not an algorithm difference. |
| D8 | σ | `1.0 - saturate(gloss)` | `roughness`, wet-adjusted (`×lerp(1,0.3,wet)`) | **KEEP per-pipe** — wet-road sigma models differ (vehicle lerps gloss→0.9). Same D/V math for the same σ; unifying the wet model is a tuning decision, not a parity defect. |
| D9 | Light iteration | sun + 6 game lights (`LightBlack` skip) + 2 cluster lights | structurally identical already | no change. |

Port plan for `main_building` (phase 2, this file only — no `.cpp`, no registers):
1. After F0 (:1268): build `SpecMaterial sm = {F0, roughness, saturate(pbrParams.z)}`.
2. Hoist `float3 skyFillB = FiniteSample(SkyElevationSample(N));` above the spec block;
   compute `float specEnvScale = SpecSceneScale(max(Luma(ambientColor.rgb), Luma(skyFillB)));`
3. Replace the three `SpecGGX_F(...)` calls with `SpecLobe(sm, ...)`; add the clearcoat
   term (σ 0.25/0.25/0.05, ×`sm.cc`) exactly where vehicle adds it.
4. `specTotal *= specEnvScale;` before `color += specTotal;` (:1343).
5. Composite `SkyHemisphereTint(skyFillB)` instead of re-sampling (:1338) — same fetch, same result.
6. Fix the stale header comment (:1181-1183: "c22 z/w unread" → clearcoat now read).

## 4. Phased plan

| Phase | Content | Visual delta | Status |
|---|---|---|---|
| **1** | Create `SpecCommon.hlsl`; `VehiclePBR_Modern.hlsl` includes it; `main()` refactor: `SpecLobe(sm,…)` at 3 lobe sites, `SpecMetalF0` :611, `SpecSceneScale` :705; delete the local lobe defs. `Glass_Vehicle.hlsl` untouched (byte-stable). | **NONE** — 6/7 CSOs byte-identical; `main()` canonical-identical (same 1135 slots / 9 tex / 1126 arith, same ops, same immediate values, only c-index assignment order moved — §6 R1) | **DONE** |
| **2** | `main_building` parity port per §3 (LH lobe, envelope, clearcoat) + stale-comment fix. | Intended: building spec now matches vehicle for same inputs; night/dusk building highlights dim with the scene (washout fix); wood/cc-materials gain the clearcoat sheen. Itemized in §6 R2. | **DONE** (fits cleanly — no register changes needed) |
| **3** | Other consumers, in order of cleanliness: (a) `Glass_Vehicle` light-path lens lobe → `SpecLobe` (see snippet — **verbatim swap, byte-provable, but the file is another lane's uncommitted 12:10 edit → coordinate first, NOT done here**); (b) `Rubber_Vehicle.hlsl` inline D×F×V → `SpecGGX_F` (verbatim → bit-identical, needs its own lane for write scope); (c) `CarPaint_Reflections` double-lobe → struct (metallic-scaled F is a real structural difference — snippet below). | (a) none (verbatim), (b) none, (c) needs algebra check | REPORT-ONLY (write scope / lane discipline) |
| **4** | Env/reflection parity (`EnvComposite` vs `bldEnv` vs `env.hlsli` successors), water Blinn→GGX, ped skin un-park. | large, needs own lanes | REPORT-ONLY |

Phase-3 snippets (not applied):

```hlsl
// (3a) Glass_Vehicle.hlsl light path — the OTHER lane's uncommitted 12:10 lens
// lobe (verbatim swap; SpecLobe's body IS this expression -> byte-provable):
// before:
float3 specLobe = D_GGX(NdotH, lensRough) * F_SchlickLH(LdotH, lensF0)
                * V_SmithCorrelated(NdotV, NdotL, lensRough);
// after:
#include "../include/SpecCommon.hlsl"          // after the existing PBR_Common include
SpecMaterial gsm;
gsm.F0    = lensF0;                            // float3(0.04,0.04,0.04)
gsm.sigma = lensRough;
gsm.cc    = 0.0;
float3 specLobe = SpecLobe(gsm, NdotH, NdotV, NdotL, LdotH);
// COORDINATE WITH THE OWNING LANE FIRST — file is their active edit.
```

```hlsl
// (3b) Rubber_Vehicle.hlsl:96-98  (bit-identical: same operands, same order)
float3 F = F_Schlick(LdotH, F0);            // before
// after:
#include "../include/SpecCommon.hlsl"
... SpecGGX_F(NdotH, NdotV, NdotL, LdotH, F0, roughness) * NdotL * lightC;   // one line replaces D/F/V triple
```

```hlsl
// CarPaint_Reflections.hlsl:164-172 — structure differs (F0 = baseColor, metallic
// scales F, two lobes with different sigma): migrate by constructing
//   SpecMaterial m1 = { baseColor.rgb * metallic, rough1, 0 };
// then spec1 = SpecLobe(m1, ...) only if the metallic multiplication stays INSIDE F0
// (F_Schlick(LdotH, baseColor)*metallic != F_Schlick(LdotH, baseColor*metallic) —
//  verify algebra before swapping; otherwise keep its own F and share only D/V).
```

## 5. Performance note (honest)

- **Phase 1: 0 runtime change** — 6/7 CSOs byte-identical and `main()` proven
  canonical-identical (same instruction stream, same immediate values, only FXC's
  c-index packing order moved — §6 R1), so no instruction's math moved.
  The win is structural: ONE include owns the lobe math, so divergence bugs of the
  `specEnvScale` class (fixed in vehicle :1045, never reached building) cannot recur —
  the fix now lives in `SpecSceneScale` and every consumer calls it.
- **Phase 2 `main_building`** (baseline 860 slots / 7 tex / 853 arith vs `main`'s
  1135 / 9 / 1126): +`ClearcoatSpec` body ×3 sites, +`SpecSceneScale` (1 max),
  +struct moves — **measured 952 slots / 7 tex / 945 arith** (+92 static,
  branchless — the same lobe cost vehicle already pays), **0 extra texture fetches**
  (sky sample hoisted, not added), **0 dynamic branches**. Still 183 slots under
  `main()`. Runtime for cc=0 materials pays the lobe×0 multiply (float 0 is
  exact; no NaN path — `D_GGX`/`V_SmithCorrelated` are epsilon-guarded).
- **Where the real sharing win lands**: rows 3/4/6/7 of the inventory currently
  carry *duplicate source copies* of the D×F×V product (Glass lens lobe — other
  lane's inline triple, Rubber inline, CarPaint inline, SkinSSS inline).
  Migrating them to `SpecCommon` removes ~3 copies of the microfacet product from the
  tree; compiled code is per-entry anyway (FXC inlines), so GPU ALU per pixel is
  unchanged for identical math — the savings are maintenance/single-fix-path plus the
  guarantee that "both pipelines using the same shared post" stays true as the lobe set
  evolves (e.g. a future GGX V-term tweak changes 1 file, 0 pipelines diverge).
- **No extra texture fetches, no new dynamic branches, no register/sampler layout
  changes** — SpecCommon is register-free; validated by `--check-shaders` (113/0) and
  by the unchanged register declarations in `VehiclePBR_Modern.hlsl`.

## 6. Receipts

**R1 — Phase 1 identity (all 7 vehicle entries + glass).**
SHA-256 of fxc output (`/T ps_3_0 /E <entry>`, temp files only — `resources/cso`
untouched), baseline vs after the SpecCommon extraction:

| Entry (→ CSO) | baseline | after phase 1 | verdict |
|---|---|---|---|
| `main` → VehiclePBR_Modern | `dcc6a199…577f` | `0a83572b…f353` | **byte-differs, value-identical** (proof below) |
| `main_building` → BuildingPBRPS | `1b050116…64d7` | `1b050116…64d7` | **byte-identical** |
| `main_rubber` → Rubber_Vehicle_Modern | `83fb249d…4b31` | `83fb249d…4b31` | **byte-identical** |
| `main_normMapVehicle` | `5e68ca71…a99b` | `5e68ca71…a99b` | **byte-identical** |
| `main_mobileVehicle` | `e826a740…abd9` | `e826a740…abd9` | **byte-identical** |
| `main_specCarFx` | `60cf80f7…f2db` | `60cf80f7…f2db` | **byte-identical** |
| `main_ps2EnvSpecFx` | `5556ee37…8d04` | `5556ee37…8d04` | **byte-identical** |
| `Glass_Vehicle` (file untouched) | `2bacfc1d…27ab` | `2bacfc1d…27ab` | **byte-identical** |

`main()` delta — **disassembly proof of value-identity** (fxc `/Fc`, both builds):

- `approximately 1135 instruction slots used (9 texture, 1126 arithmetic)` — **before AND after**.
- 43/43 immediate `def` value-sets equal; 1117/1117 body lines equal after
  canonicalizing `cN` → its immediate value (script: parse `def cN, …` per file,
  rewrite operands, diff → **empty**).
- Nature of the byte diff: FXC packs literals into the immediate c-register pool
  (c32+, c114+) in first-appearance order; `SpecMetalF0`/`SpecSceneScale` now live
  in the include (earlier in the translation unit), so the same 43 value-groups got
  re-indexed (e.g. `(-0.15, 0.5, 1, 0.45)` = c36→c32). Same ops, same operands,
  same values → **runtime output bit-identical**; only the CSO bytes shuffle.
- All other 6 entries: byte-identical ⇒ zero source of truth moved for them.

**R2 — Phase 2 building delta (expected, intentional; only `main_building` moved).**

| Entry | after phase 1 | after phase 2 |
|---|---|---|
| `main_building` | `1b050116…64d7` | **`540afc86…a683` (CHANGED — the parity port)** |
| other 6 + Glass | (R1) | **all SAME as phase 1** |

Static slots `main_building`: **860 (7 tex / 853 arith) → 952 (7 tex / 945 arith)**
(+92: three `ClearcoatSpec` bodies + envelope max + struct moves; **texture count
unchanged at 7 — 0 extra fetches**, proving the sky-sample hoist; still 183 slots
under `main()`'s 1135). Intended visual deltas per §3: LH Fresnel (≤0.001 abs on
sub-0.02 tinted F0 only), `specEnvScale` night/dusk envelope, clearcoat lobe on
cc>0 rows (wood/floorboards 0.1 — cc=0 rows add exactly 0).

**R3 — Compile validation.** `python tools/fast_build.py --check-shaders` →
**`113 passed, 0 failed` (2.95 s), "All shaders valid"** — every entry point in the
project recompiles, including all 7 `VehiclePBR_Modern.hlsl` entries, `Glass_Vehicle`,
`BuildingPBRPS` and every `SpecCommon.hlsl` include dependent.

**R4 — Existing vehicle receipts stay byte-stable.** `[VehRefl]`, `[VehGlassRefl]`,
`[VehAmbient]`, `[VehSun]`, `[Veh]` correlation lines are emitted from
`src/render/vehiclePipe.cpp` (**untouched — zero `.cpp` edits in this lane**) and the
vehicle shader-side inputs are unchanged by construction: 6/7 entries byte-identical,
`main()` canonical-identical (R1). Spec washout behaviour (`specTotal *=
specEnvScale`): expression moved verbatim into `SpecSceneScale(ambScale)` =
`max(ambScale, 0.15)`, same operand order, `envCol *= specEnvScale` (:821) and
`specTotal *= specEnvScale` (:1049) both still fed by the same hoisted
`ambScale/max(Luma(ambientColor), Luma(skyFill))` — proof = R1.

**R5 — `.cpp` validation.** Not applicable: zero `.cpp` files edited. The upload
contract (`pipeUploadPBR` c22/c23 = `{gloss, spec, clearcoat, subsurface}` /
`{tintR,G,B,0}`, c24 ambient, c20.x ibl weight, s3 IBL bind) already carried every
constant the port reads — no register change, no upload-site change, no
`buildingPipe.cpp`/`vehiclePipe.cpp` coordination needed.

---

Fix type: universal specular architecture | Duration: 2026-12-31 (phase 1+2 implemented and validated in one pass; phase 3/4 report-only) | Files: shaders/include/SpecCommon.hlsl (new), shaders/ps/VehiclePBR_Modern.hlsl, shaders/ps/Glass_Vehicle.hlsl (read, intentionally untouched), docs/reports/universal-specular.md

---

## 7. Building/vehicle separation (structural split, 2027-01-01)

User directive @497@: "building pbr should be separated from vehicle, they
shouldn't share code; move all the stuff shared to common files and reconstruct
and fix the system properly from there so speculars aren't married to the
vehicle system through any weird bridges."

**Answer first:** `BuildingPBRPS.cso` no longer compiles out of
`shaders/ps/VehiclePBR_Modern.hlsl`. The building entry now has its own
translation unit, `shaders/ps/BuildingPBRPS.hlsl` (entry name `main_building`
unchanged, output CSO name and `IDR_BUILDINGPBRPS 239` unchanged). The only
things the two pixel shaders share are **include files**:
`shaders/include/PBR_Common.hlsl` (register-free umbrella),
`shaders/include/quality.hlsli` (feature macros),
`shaders/include/SpecCommon.hlsl` (register-free direct-specular lobe set) and
the **new** `shaders/include/PBRSharedPS.hlsl` (the PS registers and helpers
both pipelines genuinely read). **All 7 pre-split CSOs are byte-identical
(SHA-256) after the split** — zero look change, zero instruction change.

### 7.1 Before / after file map

| | before | after |
|---|---|---|
| vehicle PS entries | `shaders/ps/VehiclePBR_Modern.hlsl` — **7** entries (`main`, `main_normMapVehicle`, `main_mobileVehicle`, `main_specCarFx`, `main_building`, `main_rubber`, `main_ps2EnvSpecFx`) | same file — **6** vehicle entries (`main_building` removed) |
| building PS entry | `main_building` inside `VehiclePBR_Modern.hlsl` (:1181-1470 pre-split) | **new** `shaders/ps/BuildingPBRPS.hlsl:75` (`main_building`) |
| shared helpers | top of `VehiclePBR_Modern.hlsl` (:118-442 pre-split) | **new** `shaders/include/PBRSharedPS.hlsl` (shared subset) + vehicle-only remainder stays in `VehiclePBR_Modern.hlsl:119-206` |
| building-only registers | `c47 bldEnv` / `c112 edgeParams` declared in the *vehicle* register block (:78-85 pre-split) | `BuildingPBRPS.hlsl:42,54` (own file only) |
| lobe math | `shaders/include/SpecCommon.hlsl` (phase 1+2, unchanged code) | same (comments updated: two consumers are now two files) |
| build wiring | `tools/fast_build.py:430-437` (pre-split) — 7 rows, `main_building` from VehiclePBR_Modern | `tools/fast_build.py:436-443` — 6 vehicle rows + `('ps_3_0','BuildingPBRPS.hlsl','main_building','BuildingPBRPS.cso')` (:443); `BuildingPBRPS.hlsl` added to the multi_entry skip tuple (:511) so no single-entry `/E main` job is generated for it |
| RC / IDs | `resources/Resource.rc:120 IDR_BUILDINGPBRPS 239 -> cso/BuildingPBRPS.cso` | **unchanged** (same CSO filename — RC needed no edit) |

Sizes: `VehiclePBR_Modern.hlsl` 1463 → **1050** lines; `BuildingPBRPS.hlsl` **338**;
`PBRSharedPS.hlsl` **326**; `SpecCommon.hlsl` 107 (comments only).

### 7.2 Include graph (after)

```
shaders/ps/VehiclePBR_Modern.hlsl          shaders/ps/BuildingPBRPS.hlsl
  ├─ include/PBR_Common.hlsl                 ├─ include/PBR_Common.hlsl
  │    ├─ microfacet.hlsli                   │    └─ (same four)
  │    ├─ env.hlsli                          ├─ include/quality.hlsli
  │    ├─ noise_cloud.hlsli                  ├─ include/SpecCommon.hlsl
  │    └─ rage_helpers.hlsli                 │    ├─ microfacet.hlsli
  ├─ include/quality.hlsli                   │    └─ (SpecMaterial, SpecLobe,
  ├─ include/SpecCommon.hlsl                 │       SpecGGX_F, ClearcoatSpec,
  │    └─ microfacet.hlsli                   │       SpecMetalF0, SpecSceneScale)
  └─ include/PBRSharedPS.hlsl                └─ include/PBRSharedPS.hlsl
       ├─ quality.hlsli                            └─ (identical — same file)
       └─ shared registers + helpers
```

`PBRSharedPS.hlsl` carries **only** what both sides read: samplers `s0 s1 s3 s5`;
constants `c5 c6-c11 c13-c18 c20 c24 c45 c48-c79 c80-c111`; helpers `Luma`,
`Content`, `FiniteSample`, `LightBlack`, `SafeNormalize`, `HalfVecSafe`,
`SkyElevation/SkySample/SkyElevationSample`, `BoundHueRatio`,
`SkyHemisphereTint`, `ClusterDir`, `ClusterResolve2` (`#if SFX_CLUSTER_LIGHTS`),
`BurleyDiffuse`, `ClusterDiffuse`. Every body is verbatim from the pre-split file.

Vehicle-only stays in `VehiclePBR_Modern.hlsl`: samplers `s2 maskTex`,
`s6 envCubeTex`; constants `c1 fxParams`, `c3 iblParams`, `c12 directDir`,
`c19 matCol`, `c22/c23` (vehicle contract), `c25-c27 viewRight/Up/Fwd`,
`c28 skyParams`, `c43 vehAlphaParams`, `c44 chromeParams`, `c46 layerCfg`;
helpers `ContentW`, `EnvComposite`, `ToViewDir`, `EnvReflUV`, `whiteNoise`, `LF`.

Building-only in `BuildingPBRPS.hlsl`: `c22 pbrParams` (pipeUploadPBR contract),
`c23 paintNoise` (specularTintRGB), `c47 bldEnv`, `c112 edgeParams`.
No vehicle register is declared or read there (see 7.3).

### 7.3 Register ownership — verified from FXC `/Fc` "Registers:" tables

Building `main_building` (16 params, identical list before and after the split):

| reg | name | uploaded by |
|---|---|---|
| c5 | directCol | shared |
| c6-c11 | lightCol[6] | shared |
| c13-c18 | lightDir[6] | shared |
| c20 | iblAmbient (reads .x only, via SkyHemisphereTint) | shared |
| c22 | pbrParams {gloss, reflectance, clearcoat, subsurface} | building cb (pipeUploadPBR) |
| c23 | paintNoise {specTintR,G,B} | building cb |
| c24 | ambientColor | shared |
| c45 | clusterParams | shared |
| c47 | bldEnv | building cb |
| c48-c79 / c80-c111 | clusterLightPos[32] / clusterLightCol[32] | shared |
| c112 | edgeParams | building cb |
| s0 / s1 / s3 / s5 | diffuseTex / envMapTex / iblTex / clusterTex | shared |

Absent from the building entry (vehicle-only, and absent before the split too):
c1 fxParams, c3 iblParams, c12 directDir, c19 matCol, c25-c28, c43
vehAlphaParams, c44 chromeParams, c46 layerCfg, s2 maskTex, s6 envCubeTex.
Vehicle `main()` reads its full 27-parameter set as before; `main_rubber` its
14-parameter set. No register was added, removed or re-mapped on any entry.

### 7.4 Receipts — byte-identity proof

FXC `ps_3_0` → temp files (no CSO writes), SHA-256, baseline = pre-split
`VehiclePBR_Modern.hlsl`, after = post-split files:

| Entry | source (after) | baseline SHA-256 | after split | verdict |
|---|---|---|---|---|
| `main` | VehiclePBR_Modern.hlsl | `0a83572b…b357f353` | `0a83572b…b357f353` | **byte-identical** |
| `main_normMapVehicle` | VehiclePBR_Modern.hlsl | `5e68ca71…2a45a99b` | same | **byte-identical** |
| `main_mobileVehicle` | VehiclePBR_Modern.hlsl | `e826a740…0aecabd9` | same | **byte-identical** |
| `main_specCarFx` | VehiclePBR_Modern.hlsl | `60cf80f7…446ef2db` | same | **byte-identical** |
| `main_rubber` | VehiclePBR_Modern.hlsl | `83fb249d…1ccf64b31` | same | **byte-identical** |
| `main_ps2EnvSpecFx` | VehiclePBR_Modern.hlsl | `5556ee37…2154d8d04` | same | **byte-identical** |
| `main_building` | **BuildingPBRPS.hlsl** | `540afc86…14d30aa683` | `540afc86…14d30aa683` | **byte-identical** |

(Raw SHA-256 worked — no canonicalisation needed: FXC emits no source path in
the CSO, and the `/Fc` bodies for all 7 entries are line-for-line identical:
`main_building` 952 slots / 7 tex / 945 arith, `main` 1135 / 9 / 1126,
`main_rubber` 593 / 3 / 590 — same as §6 R1/R2. Parameters list equal 16:16,
27:27, 14:14, 5:5, 3:3, 1:1, 2:2. Building = the §6-R2 phase-2 output, so the
split preserves the phase-2 result exactly, as required.)

### 7.5 Validation

- `python tools/fast_build.py --check-shaders` → **`113 passed, 0 failed`**
  (2.7 s, "All shaders valid"). Count unchanged because the job moved from
  `VehiclePBR_Modern.hlsl [main_building]` (7th vehicle job) to
  `BuildingPBRPS.hlsl [main_building]` (new multi_entry row) — same total jobs.
- `get_shader_list()` → 111 compile jobs, zero duplicate outputs,
  `BuildingPBRPS.cso` still matched against `_embedded_cso_names()` (RC row
  found) → same output set as before.
- fxc stderr empty for `main_building`, `main`, `main_rubber` (no new warnings).
- `.cpp` edits: **none** → `cl /Zs` not applicable. `tools/` edits are Python
  only (`fast_build.py`, `fix_build.py` stale legacy table row) — exercised by
  the `--check-shaders` run.

### 7.6 Follow-ups (reported, not applied — out of this lane's write scope)

1. `src/render/shader_variants.cpp:126` — row 77 still labels the building
   entry's source as `"VehiclePBR_Modern"`:
   `{ IDR_BUILDINGPBRPS, "VehiclePBR_Modern", "main_building", SVQ_HIGH, SVF_ENV_REFLECTION, 77 }`.
   Nothing loads from that string (descriptor only, used by
   `ShaderVariant_Describe` → `[ShaderVarBind] name=…`); ordinal 77 / quality /
   features are unchanged, so the variant key hash is unaffected. A one-line
   label change to `"BuildingPBRPS"` makes the `[ShaderVarBind]` line accurate
   again. Not edited here (src/render is another lane's scope).
2. Comment-only stale references in `src/` (no functional effect):
   `src/render/building_materials.h:16` ("this project's VehiclePBR_Modern.hlsl
   declares…"), `src/render/menu_settings.cpp:1595`
   ("main_building in VehiclePBR_Modern.hlsl"), `src/render/pipeline_shaders.cpp:295`
   (slot-count heuristic comment), `docs/reports/*` references to
   `VehiclePBR_Modern.hlsl [main_building]`.
3. `tools/fix_build.py` (documented superseded legacy builder) — its
   `multi_entry` row for `BuildingPBRPS.cso` was retargeted to
   `BuildingPBRPS.hlsl`; its single-entry walker is pre-existing stale for
   other multi-entry files too (unchanged behaviour).

---

Fix type: building/vehicle shader separation | Duration: 2027-01-01 (single pass; split + wiring + byte-identity proof + 113/0 validation) | Files: shaders/ps/BuildingPBRPS.hlsl (new), shaders/include/PBRSharedPS.hlsl (new), shaders/ps/VehiclePBR_Modern.hlsl, shaders/include/SpecCommon.hlsl (comments), shaders/include/quality.hlsli (comment), tools/fast_build.py, tools/fix_build.py (legacy table row), docs/reports/universal-specular.md
