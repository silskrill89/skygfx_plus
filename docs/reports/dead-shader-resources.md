# Dead shader resources — never-loaded `IDR_*`, unembedded `.cso`, dead HLSL

Date: 2026-12-31 · Lane: documentation sweep (source-coverage-map §8 / §5) · **Report only — no
code or `Resource.rc` changes** (build/resource files owned by other lanes).
Re-verified 2026-12-31 by grep: every claim below was re-checked against the live tree.

## A. Embedded but never referenced in `src/` (4)

Defined in `resources/resource.h`, embedded as `RCDATA` in `resources/Resource.rc`, **zero
references anywhere in `src/`** (and absent from the `shader_variants.cpp` table) — dead weight
in the ASI:

| Resource | Resource ID | Likely source | Status |
|---|---|---|---|
| `IDR_CLOUDSSKYPS` | (see `resource.h`) | cloud/sky PS | DEAD — 0 `src/` refs (re-verified) |
| `IDR_CUSTOMBUILDINGVS` | (see `resource.h`) | building VS | DEAD — 0 `src/` refs |
| `IDR_NORMMAPBUILDINGPS` | (see `resource.h`) | normal-map building PS | DEAD — 0 `src/` refs |
| `IDR_NORMMAPVEHICLEPS` | (see `resource.h`) | normal-map vehicle PS | DEAD — 0 `src/` refs |

**Borderline (5th):** `IDR_SKINPBR` — embedded, referenced exactly once in `src/`: the loader
line is **commented out** (`pipeline_shaders.cpp:509`) and it is absent from the variant table.
Dead at runtime today; could be revived by uncommenting (deliberate? confirm with the PBR lane).

## B. Compiled but never embedded (13 `.cso`)

On disk in `resources/cso/` but **0 references in `resources/Resource.rc`** (re-verified one by
one) — compiled by FXC, never shipped inside the ASI:

`GTA_SA_ModernColor`, `HairEnhance`, `IBL_SkyCloud`, `PBR_Lighting`, `SkinEnhance`,
`VehiclePBR_GTA5`, `grassSwayVS`, `iiiTrailsPS`, `mobileBuildingVS`, `pedPBRVS`, `postfxVS`,
`ps2BuildingSSSVS`, `vectorMotionBlur`

Effects: (a) wasted build time compiling 13 shaders every full build, (b) `resources/cso/`
inventory (117) overstates what the DLL actually carries (104 `RCDATA` rows).

## C. Dead root HLSL sources (2)

| Source | Status |
|---|---|
| `shaders/stochasticBuildingPS.hlsl` | dead root source — no build rule, no consumer (documented in `deep-audit-shaders.md` §6) |
| `shaders/unifiedPipe.hlsl` | dead root source — no build rule, no consumer |

(`buildingPipePS` duplicate stems also noted in `deep-audit-shaders.md` §6.)

## D. Loader-idiom inconsistency (not dead, but surprising)

| Resource | Idiom | Expected |
|---|---|---|
| `IDR_GRASSPS` | raw `FindResource` | `ownPS`/`ownVS` |
| `IDR_NEOVEHICLEONEVS` | raw `FindResource` | `ownPS`/`ownVS` |

Documented nowhere before this file — future edits that assume all shaders load through
`ownPS/ownVS` will miss these two.

## Recommended follow-ups (for owning lanes — not done here)

1. Build lane: drop the 13 unembedded entries from the FXC build list, or embed them if they are
   load-bearing for a pending feature (likely candidates: `VehiclePBR_GTA5`, `pedPBRVS`).
2. Resource lane: remove the 4 dead `RCDATA` rows + `resource.h` defines, or leave with a
   `// DEAD:` comment at the `resource.h` site (source-coverage-map §7.5 suggested comments).
3. PBR lane: decide `IDR_SKINPBR` (revive loader line vs. delete).
4. AGENTS.md §Gotchas now carries the summary (appended 2026-12-31).

Footer: `Fix type: documentation sweep (source-coverage §8) | Files: docs/reports/dead-shader-resources.md`
