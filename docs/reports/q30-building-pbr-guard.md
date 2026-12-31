# Q30 — PBR `bldLogPbrTex` wiring + TAC_OPAQUE ALWAYS guard

Lane: fixer. Scope: `src/render/buildingPipe.cpp` only (+ this report).
Date: 2026-12-24 ~09:47 UTC. HEAD dirty tree.

## Findings before edit (duplicates / pre-existing wiring)

| Item | State in tree | Action |
|---|---|---|
| `bldTacOpaqueAlphaGuard` config key | Already present in `src/core/main_config.cpp` (`:452-453`, `:954` legacyFaithful zero, `:2408-2410` parse/clamp, `:2681-2682`, `:2748`, `:2992-2993`, `:3467` save) and `src/skygfx.h:909` | No config edits needed (out of scope) |
| `bldLogPbrTex` helper | `src/render/bld_receipts.cpp:1736` (Q25), decl `bld_receipts.h:99` | Not touched |
| `bldLogPbrTex` PBR call site | **Already wired**: `src/render/buildingPipe.cpp:4244` inside the per-mesh PBR body (after every PS selection, near `bldPbrTexReceipt`/`bldTexDbMissReceipt` `:4181`); 1 occurrence in the file. Also called from `bld_material.cpp:291` (stage-0 guard) | **No double-call added** |
| TAC_OPAQUE `ALWAYS` bypass | `buildingPipe.cpp:4526-4548`: F2 (`!texAlphaFormatCarriesAlpha` via `bldTexFormatCarriesAlpha`) was live **unconditionally**, not behind the key | Gated by `bldTacOpaqueAlphaGuard` (this edit) |

## Edit anchor (`src/render/buildingPipe.cpp`)

`buildingPipe.cpp:4526-4536` (PBR callback, `texAlphaClass == TAC_OPAQUE` branch):

```cpp
const bool tacOpaqueGuard = config && config->bldTacOpaqueAlphaGuard != 0;
const bool forceAlways = !tacOpaqueGuard || (tacAlphaCarrying != 1);
```

- `bldTacOpaqueAlphaGuard == 0` (default, NULL config treated as 0): `forceAlways = true` — the
  pre-F2 `ALWAYS` bypass is unchanged (`[BldTAC] forceALWAYS=1` for TAC_OPAQUE, as before Q30).
- `bldTacOpaqueAlphaGuard == 1`: gate active — only a proven non-alpha format (0) or unprovable
  (-1) forces ALWAYS; a proven alpha-carrying format (1: DXT2-5, A8R8G8B8, A8B8G8R8, A1R5G5B5,
  A4R4G4B4, A8, A8L8) keeps the entry alpha test (`alphaTestForced = false`).
- `[BldPbrTex]` (`bldLogPbrTex` call at `:4244`) is untouched and independent of this key; its
  `alphaDec` string is unchanged.
- `legacyFaithful` outer gate `!bldLegacyFaithful()` on `:4471` unchanged (B6 still skips the whole block).
- **Conflict flagged → resolved by orchestrator (2026-12-24 follow-up):** the tree's F2 gate was
  live by default (Q66 proof report `class-g-splat-gate-code-proof.md` R2 "PASS (policy F2
  live)"). Decision: the live F2 guard must not regress by default; semantics stay
  `1 = gate active`, and the **default value is now 1 everywhere** so a fresh/default config keeps
  the F2 gate. `buildingPipe.cpp:4535-4536` logic unchanged. `applyLegacyFaithfulOverrides`
  still forces 0 for legacyFaithful parity (`main_config.cpp:954`).
  - `main_config.cpp:2406-2412` `readint(..., 1)` (missing key -> 1; explicit INI `0`/`1` wins, clamped 0..1)
  - `main_config.cpp:2683-2684` fresh-INI written default `"1"` + comment
  - `main_config.cpp:2750` `ADD_IF_MISSING(..., "1")` (existing INI without the key migrates to 1)
  - `main_config.cpp:452-453` `refreshIni` and `:2994-2995` `saveConfigTo` keep the 0/1 clamp (no default assumption)
  - `skygfx.h:909-912` field comment updated (default 1, legacyFaithful forces 0)
  - `buildingPipe.cpp:4532-4534` comment updated (logic unchanged)

## Hardening audit of edited region (PBR cb `:4470-4615`)

- Null guards: `config` checked before deref in the new line; `material->texture` null-safe in
  `bldTexFormatCarriesAlpha` (`bld_receipts.cpp:1378` -> -1) and in `tacTexName` (`:4475-4476`);
  `bldLogPbrTex` normalizes NULL name/ps/alphaDec/s1 (`bld_receipts.cpp:1699-1702`), fixed-size
  buffers, `_snprintf` + explicit NUL termination.
- Refcounts/AddRef: none in the edited path; no COM/QI/AddRef/Release, no allocation.
- State restore: saved `savedAlphaRef`/`savedAlphaTestEnable` initialized before
  `RwRenderStateGet`; `alphaTestForced` only true when a state write happens; restore path
  (`:4589-4608`) pushes all three layers + `_rwD3D9RenderStateFlushCache()` + L3 pin, unchanged.
  No device call without `d3d9device` guard.
- Non-finite: no float arithmetic added.
- Fault/SEH: no SEH added or required; path is pure integer compares + cached level desc.

## Validation

`python tools/fast_build.py --fastest` (cwd `C:\Dev\shaisse_hub\skygfx_plus`), exit code **0**,
4.61s, 0 shaders compiled / 96 up-to-date / 0 failed, MSBuild Release|Win32 incremental,
`build/obj/Release/buildingPipe.obj` rebuilt 09:47:52 UTC (source 09:47:46), ASI
`E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,948,096 bytes**, 0 errors, 0 warnings in output.

Verification greps:
- `grep -n "bldLogPbrTex(" src/render/buildingPipe.cpp` -> 1 hit (`:4244`) — no duplicate.
- `grep -n "bldTacOpaqueAlphaGuard" src/render/buildingPipe.cpp` -> `:4532`, `:4535`.
- `grep -n "bldTexFormatCarriesAlpha" src/render/buildingPipe.cpp` -> `:4474` (policy input),
  definition `src/render/bld_receipts.cpp:1372`.
- `grep -n "bldTacOpaqueAlphaGuard" src/core/main_config.cpp src/skygfx.h` -> key wired
  (config lane, pre-existing).

### Follow-up validation (default -> 1)

`python tools/fast_build.py --fastest` (cwd `C:\Dev\shaisse_hub\skygfx_plus`), exit code **0**,
121.78s (header change rebuilt all TUs), 0 shaders compiled / 96 up-to-date / 0 failed, MSBuild
Release|Win32, ASI `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,948,096 bytes**, 0 errors.
Default-path greps: `readint(..., 1)` at `main_config.cpp:2410`, fresh INI `"1"` at `:2684`,
`ADD_IF_MISSING(..., "1")` at `:2750`, legacyFaithful override `= 0` at `:954`, consumer
`buildingPipe.cpp:4535-4536`.

## Observation (out of scope, not edited)

`bldLogPbrTex` overflow-flush (`bld_receipts.cpp:1776-1787`): on MSVC `_snprintf` returning -1
the break leaves `line` possibly unterminated before `dbglog("%s", line)` — only reachable after
the 64-tuple cap + 5 s overflow window; candidate for a bld_receipts hardening lane.

Fix type: hardening/class-G | Duration: 2026-12-24 09:45-09:50 UTC | Files: src/render/buildingPipe.cpp, docs/reports/q30-building-pbr-guard.md
