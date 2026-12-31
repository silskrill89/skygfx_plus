# PERF WAVE 2 — Building PBR fast path (#3 sampler cache, #8 diag/receipt gate)

## Objective
Reduce per-mesh CPU overhead in building PBR path (sampler/device-state query caching + diag-gated receipt/classification fast paths) in `src/render/buildingPipe.cpp`, `src/render/bld_material.cpp`, `src/render/bld_receipts.cpp` only.

## Edits (file:line)

### 1) Sampler/device-state query caching (#3, building) — `src/render/bld_material.cpp`
- `src/render/bld_material.cpp:90-96` — added per-callback sampler-generation cache state (`s_bldSamplerGen`, `s_bldS3Canon/s_bldS3CanonGen`, `s_bldS0Mip*`). Cache confirms already-canonical tuples / previously-guarded s0 d3d; invalidation forces real device read.
- `src/render/bld_material.cpp:607-629` (`bldInvalidateTexture` / `bldInvalidateTextures`) — bump `s_bldSamplerGen` and drop s3/s0 sampler cache on raw texture bind/writer invalidation (TagRenderCB/raw draw paths already call these). Keeps cache coherent with existing dedupe invalidation.
- `src/render/bld_material.cpp:342-372` (`bldSamplerGuardS3`) — fast path: when s3 was already confirmed canonical for current sampler generation, skip 6x `GetSamplerState` + receipt work; still synthesizes a canonical `entry` when caller needs first-capture. On real read/write path, marks s3 canonical for current generation. Preserves first non-canonical receipt behavior (first observation still takes slow path).
- `src/render/bld_material.cpp:252-275` (`bldSamplerGuardStage0Mip`) — skip redundant `GetSamplerState(0,...)` when same d3d already guarded in current generation and entry is already captured; on real path sets cache after guard. s0 mip guard remains on texture-bind miss path (only when texture changes / bind happens) as before.
- `bldSamplerForceLinear` (s1/s2) unchanged in semantics; it remains on non-dedupe bind path in `bldSetTexture` (`stage==1||2` only after miss/bind). No change to s1 dedupe-hit behavior.

### 2) Diag-hot gate + receipt fast path (#8, building) — `src/render/bld_receipts.cpp`, `src/render/buildingPipe.cpp`
- `src/render/bld_receipts.cpp:5-24` — added `bldDiagHotCached()` (cached once per render frame). Hot when `config && config->diagLevel <= 0` (full diagnostics) OR `config->postfxDumpDebug != 0`. Default false when config missing. Refreshes per frame so diagnostics toggle is observed.
- `src/render/buildingPipe.cpp:54` — extern decl for `bldDiagHotCached()`.
- `src/render/buildingPipe.cpp:4050` (PBR callback, per-atomic) — compute `const bool bldDiagHot = bldDiagHotCached();` once before mesh loop.
- PBR mesh loop gates (perf hot path): `bldProbeStage0` (`:4083` guarded), `bldPbrTexReceipt` + `bldLogPbrTex` tuple receipt block (`:4335-4365` guarded), `bldDrawSortRecord` (`:4371` guarded), `bldDoorWallReceipt` (`:4542` guarded), `bldWallDepthReceipt` (`:4661` guarded), `bldPSProbe` (`:4690` guarded).
- PS2/Xbox/Sphere callbacks: gated `bldWallDepthReceipt` and PS probes behind `bldDiagHotCached()` (`PS2 :2153/:2174 area -> :2148/:2158`, `Xbox :2532 -> :2528`, `Sphere PS probe :2976 -> :2975`).
- `bldTexDbMissReceipt` left active (not gated off) to preserve important first-seen/error miss receipts; it is already bounded/capped and returns early on valid hits.

### 3) Preserved (not changed)
- Per-atomic quarter-depth prepass bracket remains (`src/render/buildingPipe.cpp:4014-4052`, batched Begin/End; no per-mesh Begin/End reintroduced). `DepthBatchBld` receipt still present.
- Terrain splat foliage gating (`bldSplatRejectFoliageVeg`) and `buildingPipe_terrainSplatPS` caller gate unchanged.
- Detile config/gating, `legacyFaithful` branches, SEH/null guards, bounded log volume unchanged.
- No vehicle files, postfx files, shaders, config, or INI touched.

## Expected savings
- Plan target: **1.5–4 ms smooth / 6–18 ms heavy combined with vehicle lane** (#3 + #8 building side).
- Building-side contribution (this lane): removes repeated per-mesh `GetSamplerState` x6 in `bldSamplerGuardS3` when s3 canonical (common case after first check per generation), skips redundant s0 mip GetSamplerState on repeated same-d3d guarded binds, and skips listed per-mesh receipt helpers when diagnostics not hot (diagLevel>=1 / no debug dump). Biggest in dense PBR building scenes (high mesh count * 6-18 sampler/device queries/mesh avoided).

## Risks
- **Diagnostic receipts reduced when non-hot:** by design when `diagLevel>0` and no `postfxDumpDebug`; full diagnostics preserved when diag hot. `bldTexDbMissReceipt` still active for first-seen miss/error attribution.
- **Sampler cache staleness:** if a raw sampler writer touches s3/s0 without invalidation path, cached canonical state could skip a needed re-assert until next invalidation. Mitigated by bumping generation in `bldInvalidateTexture(s)/bldInvalidateTextures()` (existing raw-writer/TagRenderCB boundaries). Behavior unchanged when cache misses/invalidates.
- **False "hot" default semantics:** `diagLevel<=0` treated as hot (matches codebase convention: 0=full diagnostics). Default false only when config missing.

## Validation
- `cl /Zs` (VS2022 Enterprise x86, `vcvars32`): attempted on `src/render/bld_material.cpp` via temp bat in `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\`.
  - Command: `cl /nologo /Zs /EHsc /std:c++17 /DWIN32 /D_WINDOWS /D_RW /D_RWD3D9 /D_CRT_SECURE_NO_WARNINGS ... /I"src" /I"external" /I"external/d3d9" /I"external/rwsdk/include/d3d9" /I"external/dxsdk/include" src/render/bld_material.cpp`
  - Result: **blocked by environment/include path, not edited-code syntax**: `skygfx.h(2)` macro redefinition warning (pre-existing command-line define), then `fatal error C1083: Cannot open include file: 'resource.h'` after adding `external/d3d9` include. No syntax error reported in edited `bld_material.cpp` before include blockage.
- No build (`fast_build.py` not run). No deploy/taskkill/INI/config writes.

## Notes
- During editing I accidentally inserted a duplicate include/extern block at top of `buildingPipe.cpp`; removed it immediately and re-added only `extern bool bldDiagHotCached(void);` near existing externs. `git diff --ignore-cr-at-eol` confirms only intended diag-gate/extern lines changed in buildingPipe.cpp; bld_material/bld_receipts are untracked workspace files with intended edits.

Fix type: perf (sampler-state cache + diag/receipt hot-path gating, building) | Duration: ~session | Files: src/render/buildingPipe.cpp, src/render/bld_material.cpp, src/render/bld_receipts.cpp, docs/reports/perf-building-fastpath.md
