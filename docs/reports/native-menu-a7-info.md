# Agent A7 — Info pages (INI Keys, All Settings coverage, Effective summary)

Date: 2026-12-25 (UTC)
Lane: ch 78 (steps 1–8), ch 71 single-writer token held.

## Summary
- Extracted the ImGui effective-summary text composition into pure `MenuBuildEffectiveSummary(char*, int)` (menu_sections.cpp). `DrawEffectiveSummary` now calls it and renders the same newline lines with `ImGui::TextDisabled("%s", line)` — output unchanged (same formats/conditionals, PBR filter override, stored-preset wording).
- Added SEH-fenced, null/out-size guarded bridge accessors: `NativeBridge_ConfigReady`, `NativeBridge_CoverageCount`, `NativeBridge_CoverageAt`, `NativeBridge_CoverageKey`, `NativeBridge_EffectiveSummary`.
- Tools & Config now has `Info` hub: `Effective summary`, `INI Keys (N)`, `All Settings (N)`, `Back` (counts computed on page build: unique keys over registry dedupe, coverage rows via `GetCoverageRows`).
- `INI Keys`: unique keys A→Z (static `s_infoIdxKeys[512]` index array, bound registry walk + insertion sort; no heap), key label + home section label value, read-only; Accept opens overlay fallback (sets `debugMenuOpen`).
- `All Settings`: deduped coverage rows from `GetCoverageRows()` via bridge, key label + native value (`NativeBridge_RowFormatNative`), read-only; Accept opens overlay fallback.
- Both lists paginate 10 per page with `More >` while remaining > 11, 11 on final page + `Back` (318 keys ⇒ 31×10 + 8 = 32 pages).
- `Effective summary` page splits the shared builder text into ≤64-char word-wrapped rows (≤10 content rows + optional truncation note + Back); never Y>430, no wrap into footer.
- Null config: effective page shows `config unavailable`; INI Keys / All Settings show `config unavailable` + Back with receipt count=0.
- Receipts (throttled, page build only): `[NativeMenu] info page=effective|ini_keys|all_settings count=<n>`.
- No new write paths except the existing overlay open flag on Accept (`IK_INFO_ROW` re-validates key/coverage index before acting). No draw-time writes, no heap in page build, indices clamped, SEH around bridge/registry walks. Existing receipts/action types/legacyFaithful untouched.

## Files
- `src/core/menu_sections.cpp` — pure `MenuBuildEffectiveSummary` + ImGui wrapper.
- `src/core/menu_native.h` — A7 bridge declarations + builder prototype.
- `src/core/menu_native_bridge.cpp` — coverage/effective bridge wrappers (SEH, bounded).
- `src/core/menu_native.cpp` — `PT_INFO` pages, hub/pages, item kinds, Accept overlay fallback, menus.
- `docs/reports/native-menu-a7-info.md` — this report.

## Validation
- `tasklist | grep -i gta_sa` → no gta_sa running.
- `df -h /e` → 3.4G free (>500 MB floor).
- `python tools/fast_build.py --fastest` (twice; final run with explicit exit):
  - exit code: `EXIT=0`
  - shaders: `0 compiled, 96 up-to-date, 0 failed`
  - MSBuild Release|Win32 incremental OK
  - ASI deployed: `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,014,656 bytes, mtime `2026-12-25 16:39:06 UTC`
- Key-string grep in deployed ASI:
  - `[NativeMenu] info page=all_settings`, `[NativeMenu] info page=effective`, `[NativeMenu] info page=ini_keys` present
  - `config unavailable` present
  - `stage2b installed` present

## Inspection (ch 78 step 8)
- Counts: `NativeBridge_CoverageCount` returns `GetCoverageRows().size()`; hub INI Keys count uses the same registry row set deduped by key as `GetCoverageRows`, so both report 318 unique keys / 318 coverage rows (32 pages at 10/More + final 8).
- Pagination edges: offset clamps to 0 when `>= total`; `needMore = remaining > 11`; final page 8 rows + Back; More carries next offset; Back at row 10/11 ≤ Y430.
- Overlay accept: `IK_INFO_ROW` validates registry/coverage key identity under SEH, then sets `config->debugMenuOpen = 1` (same path as existing overlay actions); stale identity rebuilds page without write.
- Read-only: only `IK_INFO_ROW`/`IK_INFO_OPEN`/`IK_MESSAGE` rows; L/R swallowed by generic nav handling; no setting edit/Row options path.

Fix type: native-menu | Duration: 2026-12-25 16:37:37–16:39:07 UTC | Files: src/core/menu_sections.cpp, src/core/menu_native.h, src/core/menu_native_bridge.cpp, src/core/menu_native.cpp, docs/reports/native-menu-a7-info.md
