# Native menu P2 (V5) — state markers, armed confirm, copy normalisation

Status: code landed in `src/core/menu_native.cpp`, build green, ASI deployed. Static/runtime-visual not captured (V6/V11). Lane: V5 (`docs/plans/gta6-look-menu-rearrangement-plan.md` §2.5-§2.8, §3 P2/V5; authority `docs/reports/gta6-menu-visual-research.md` §4/§6/§9). Snapshot: 2026-12-25 UTC. HEAD `24d911a297542d35f1b62325ebcc4aa92d1cc722` (untracked worktree before/after; single-writer token held for `src/core/menu_native.cpp`).

## What changed (src/core/menu_native.cpp only)

| # | Item | Implementation |
|---|---|---|
| 1 | Marker string normalisation (drawn row text only) | Hard override value: `[OVR]` -> `[LOCKED]` (vi-pink). Water/reflection override lock: `[lock]` -> `[LOCKED]` (vi-pink). Restart label suffix: ` (restart)` -> ` [RESTART]` (vi-peach). Inactive gate stays `[GATED]` (vi-aqua). RO stays `[RO]` (muted lavender, core-appended). Added `[MODIFIED]` (vi-lime) for editable changed rows only (`!isRo && !gate && !wlock && NativeBridge_RowIsChanged`), SEH-fenced read-only probe. `[OFF]`/`[ERROR]` supported in marker colour map; section-OFF desc note now ends with ` [OFF]` (peach) while title keeps `(OFF)` per spec. No error rows invented. |
| 2 | Marker accent colours (Style Spec v1) | `Style_FindTrailingMarker` + `Style_MarkerColor` (exact tokens: LOCKED=`kViPink`, RESTART=`kViPeach`, GATED=`kViAqua`, MODIFIED=`kViLime`, RO=`kViTextSecondary`, OFF=`kViPeach`, ERROR=`kViCoral`). DrawMenuRow splits base/marker: base keeps row/value colour, marker draws in accent colour. Armed rows stay fully on-solid (no split). Split applies to left-aligned labels and right-aligned values only (centered More/Back never carry markers). |
| 3 | Truncation safety (markers never split) | `Style_TruncateToWidthKeepMarker`: if pixel truncation drops a known trailing marker, recompose as truncated-base + whole marker; extreme narrow case keeps marker alone (never splits marker). `AppendMarker` unchanged (already shortens value first). |
| 4 | Armed-confirm state (press-twice rows) | `IsArmedConfirmRow` (read-only) detects armed preset/reset/named-confirm rows via existing confirm state (`PresetConfirmArmed`/`ResetConfirmArmed`/`NamedConfirmArmed`; no writes, no clock writes). Selection bar prepass passes armed -> `Style_DrawSelectionBar(..., armed)` uses solid `kViSelectedSolid`; DrawMenuRow uses `kViTextOnSolid` for armed+selected row text. Existing ` [press again]` label suffix retained; no blink; disarmed path returns to translucent `kViSelectedBar`. |
| 5 | Footer left note | Omitted (optional per plan/V4; avoids clash with Back Y=430 and vanilla right helper). |
| 6 | Copy normalisation | No drawn `+` strings remain (`Diag Forward+` exists only in `BuildCrumbs` receipt/log path, untouched per task rule). No mod name in drawn strings. Uppercase/title/bundle conventions unchanged (V4). |
| 7 | V3 R1 ruling | Kept selection bar on all selectable rows INCLUDING read-only rows (selectable; Accept opens options/overlay). Non-selectable rows (group header/desc/message) no bar. (No code change needed; existing gating preserved.) |
| 8 | One-shot receipt | `if (dbglog_first("NativeMenu.style_state_markers")) dbglog("[NativeMenu] style markers locked=1 restart=1 gated=1 modified=1 ro=1 off=1 error=1 armed=1");` in install-success block after chrome receipt. Key hashes to dbglog_first slot 4 (free against literal keys in `src/**` at build time). Existing receipt tags/formats unchanged. |

## Hardening / leak pass

- No heap/new/malloc. New stack buffers only (`lblBase[128]`, `vBase[96]`, `base[128]`, `baseDisp[128]`), all NUL-terminated; memcpy bounded + explicit NUL; snprintf sized.
- No clock/state writes in draw. `IsArmedConfirmRow`/confirm probes read tick/state only (existing read-only contract). No `StyleClocks_*` writes.
- No writes to sprites/background/config/INI; no render-state writes.
- CFont restore unchanged (hook snapshot/restore around draw). SEH fences unchanged.
- `IsArmedConfirmRow`/marker helpers are pure/read-only; no new timers.

## Validation

- `tasklist | grep -i gta_sa` -> no process.
- `df -h /e` -> `E: 112G 108G 3.4G 97% /e` (>500 MB free).
- Build: `python tools/fast_build.py --fastest` (first attempt failed due a local splice leftover brace during edit; fixed immediately; second attempt green). Exit 0. 96 shaders up-to-date / 0 failed. MSBuild Release|Win32 incremental OK. 0 warnings/errors in final build.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,069,952 bytes, mtime 2026-12-25 18:04 UTC (ls), sha256 `6eb32f35ab3574c90efdad1f7f7294d74fed99a581a4892b3572d4c940eae7da`.
- Source mtime: `src/core/menu_native.cpp` 2026-12-25 18:04:14.437478600 +0000 (< deployed ASI/build result).
- ASI strings (`grep -ao`): `stage2b installed` present; `[NativeMenu] style markers locked=1 restart=1 gated=1 modified=1 ro=1 off=1 error=1 armed=1` present; `NativeMenu.style_state_markers` present.

## Frozen/unchanged

Hooks/table/slot-4/action ids/screen-27 row/pagination/8 cats/29 sections/361 rows/receipts formats/INI persistence/legacyFaithful unchanged. `menu_sections.cpp`, `menu_native.h`, `menu_native_bridge.cpp`, `menu_core.*`, `menu_settings.cpp`, `menu_rows.cpp`, `debugmenu_ui.cpp`, `build/skygfx.vcxproj` untouched. No L1/R1 tab input; no new page/item kind.

## Risks / follow-up (V6/V11)

- Visual/runtime acceptance not run here (armed solid bar + on-solid text contrast, marker colours, OFF desc marker, MODIFIED visibility, 640x448/1080p) — V6/V11.
- `dbglog_first` slot collision is statically checked (slot 4 free) but not runtime-proven; V11 log grep.
- `[MODIFIED]` probe adds one SEH-fenced `NativeBridge_RowIsChanged` call per visible editable non-locked/gated setting row (max ~10/page) — acceptable, read-only.
- `BuildCrumbs` still contains `Diag Forward+` for receipt/log crumbs (not drawn); left untouched per "do not touch receipts/tags/log text".
