# Q43 — EDED attach + default-off WIND gate

## Result

- `myPluginAttach` now chains `&& EDEDPluginAttach()` after `TexDBPluginAttach()` and emits one bounded receipt on success:
  `[EDED] attached=1 ededAtmOffset=0x%X` (guarded by `dbglog_first("EDED_attach")`).
- All WIND/EDED-atomic consumer paths in scope are gated on `config && config->ededWindEnable != 0`.
  With the default `ededWindEnable=0` (already defaulted/zeroed under `legacyFaithful` in `main_config.cpp`),
  `GetDefinedShader` results are treated as `DefinedVertexShader::DEFAULT`, matching pre-attach rendering exactly.
- No edits to `src/core/main_config.cpp`, `src/skygfx.h`, or `src/rw/extendedplg.cpp` (already finalized / no missing export).

## Changes by file

- `src/core/main_hooks.cpp`
  - Added local `extern RwInt32 ededAtmOffset;`.
  - `myPluginAttach`: `bool ok = PipelinePluginAttach() && PDSPipePluginAttach() && TexDBPluginAttach() && EDEDPluginAttach();`
    then bounded receipt when `ok`, returns `ok ? 1 : 0`.
- `src/render/motion_fx.cpp`
  - `motionFx_windOwned`: returns `false` immediately when `!config || config->ededWindEnable == 0`; otherwise keeps the existing `GetDefinedShader(atomic) == WIND` check.
- `src/render/buildingPipe.cpp`
  - PS2 callback (`GetDefinedShader` at former line 1951), Xbox callback (2344), PBR callback (3785):
    compute `definedVertexShader = (config && config->ededWindEnable != 0) ? GetDefinedShader(atomic) : DefinedVertexShader::DEFAULT`.
    This gates the WIND VS swaps (`ps2BuildingWindVS` / `xboxBuildingWindVS`), `setWindParams`, the WIND vertex-alpha lane,
    and WIND tree probes while preserving all existing guards/receipts/legacyFaithful paths.

## Grep sites (in scope)

- `src/core/main_hooks.cpp`: lines 133-145 — attach chain + `[EDED]` receipt.
- `src/render/motion_fx.cpp`: `motionFx_windOwned` lines 213-222 — gated.
- `src/render/buildingPipe.cpp`: three `GetDefinedShader` results at lines 1951-1956, 2349-2353, 3794-3798 — gated.
- Out-of-scope observed sites reviewed, no change needed:
  - `src/rw/extendedplg.cpp`: plugin registration/reader/writer + `ededConstruct` (`forceWindShader`); untouched.
  - `src/rw/gta.h`: declarations only.
  - `src/core/main_config.cpp`, `src/skygfx.h`: `ededWindEnable` key/default/legacyFaithful zero already implemented.
  - `src/render/bld_variants.{h,cpp}`, `src/render/pipeline_shaders.cpp`, `src/render/bld_shared.h`: WIND shader handles/capability descriptors only; no EDED-atomic consumer.

## Hardening pass (touched code)

- No allocations/refcounts/resources introduced in changed code.
- `config` pointer null-guarded in all new gates; `GetDefinedShader` retains its own null/`ededAtmOffset <= 0` guard.
- Receipt is bounded once via `dbglog_first`; not emitted on failed attach; `ededAtmOffset` read only after successful attach.
- Attack/stream side unchanged (`EDEDPluginAttach` still idempotent, latched on partial failure).

## Validation

Command:

```text
python tools/fast_build.py --fastest
```

Result (final run):

```text
Build Summary (3.70s total):
  Shader Compilation     0.40s
  MSBuild                3.12s
  Deploy                 0.14s
EXIT=0
```

- Shaders: 96 unique CSO(s), 0 compiled, 96 up-to-date, 0 failed.
- MSBuild: incremental Release|Win32 succeeded; output `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,948,608 bytes**.
- Deploy: ASI already deployed (2,948,608 bytes - post-build).
- Errors: none.
- Skips: none assigned beyond default `--fastest` shader skip notes (15 shader(s) without IDR entry).

Fix type: dead-source | Duration: 2026-12-24T09:47Z-2026-12-24T09:51Z | Files: src/core/main_hooks.cpp, src/render/motion_fx.cpp, src/render/buildingPipe.cpp, docs/reports/q43-eded-wind.md
