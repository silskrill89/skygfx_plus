# R02b — W04 world_assets build wiring

Date: 2026-12-25 (UTC)
Scope: build/skygfx.vcxproj, build/skygfx.vcxproj.filters, this report only.

## Diff summary

`build/skygfx.vcxproj` (LF, no BOM — preserved):
- Added `<ClInclude Include="..\src\world\world_assets.h" />` after `..\src\race\race_internal.h` in the headers ItemGroup.
- Added `<ClCompile Include="..\src\world\world_assets.cpp" />` after `..\src\race\race_data.cpp` in the sources ItemGroup.

`build/skygfx.vcxproj.filters` (CRLF, UTF-8 BOM — preserved):
- Added ClInclude `..\src\world\world_assets.h` under `<Filter>src</Filter>`.
- Added ClCompile `..\src\world\world_assets.cpp` under `<Filter>src</Filter>`.

Note: `AdditionalIncludeDirectories` already contained `..\src\world` in all four configs, so no include-path change was needed.

## Hardening / leak pass

- XML parse OK for both files (ElementTree).
- Entry counts: vcxproj 346 Include attrs, filters 21; duplicate Include values: none.
- All file-path Include entries exist on disk (only non-path Includes are the `Release|Win32` / `Debug|Win32` config conditions and the filter names external/resources/shaders/src).
- Line endings / BOM unchanged per file.
- No other files touched.

## Call-site check (W10 follow-up)

Grep across `src/` for `WorldAssets_LoadFromConfig` / `world_assets.h`:
only `src/world/world_assets.h` (decl, line 140) and `src/world/world_assets.cpp` (impl line 1407, self-include line 10).
No `src/core/main*.cpp` caller exists -> per brief, no calls were added. W10 must wire `WorldAssets_LoadFromConfig(cfg, gameDir)` from core init. Note: since nothing references it yet, the linker may /OPT:REF its code out of the ASI (ASI size unchanged is expected).

## Validation

- Quiet window: `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` -> "No tasks are running which match the specified criteria." (checked immediately, no wait needed).
- `python tools/fast_build.py --fastest` -> exit 0 (1 attempt, no retries), 7.07s; MSBuild Release|Win32 incremental 6.54s, 0 shader failures.
  - Full log: `/tmp/build_w04.log`.
- Artifacts after build:
  - `E:/games/gtasa_skygfx_plus/skygfx.asi` — 3,128,320 bytes, mtime 2026-12-25 19:08:24.952 UTC (deployed by post-build; "ASI already deployed").
  - `build/obj/Release/world_assets.obj` — 164,131 bytes, mtime 2026-12-25 19:08:21.790 UTC.
- No errors/warnings mentioning world_assets in build log.

Fix type: world | Duration: 2026-12-25T19:08:06Z-2026-12-25T19:08:24Z | Files: build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R02b-world-assets-wire.md
