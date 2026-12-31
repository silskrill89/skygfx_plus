# Native menu P3 (V7) — motion clocks wiring and draw-only easing

Status: code landed in `src/core/menu_native.cpp`, build green, ASI deployed. Runtime-visual not captured (V9/V11). Lane: V7 (`docs/plans/gta6-look-menu-rearrangement-plan.md` §2.6, §3 P3/V7; authority `docs/reports/gta6-menu-visual-research.md` §5). Snapshot: 2026-12-25 UTC. Single-writer token held for `src/core/menu_native.cpp`; no other source touched.

## What changed (`src/core/menu_native.cpp` only)

| # | Item | Implementation |
|---|---|---|
| 1 | Clock writers wired (input/open/rebuild only) | `StyleClocks_OnPageOpen(GetTickCount(), RowY(0))` in `OpenNativeRoot`; `StyleClocks_OnPageOpen(GetTickCount(), -1)` in `PushPageState` and `PopPageState` (successful pop); `StyleClocks_OnRebuild(GetTickCount(), -1)` at the end of `RebuildPage` (also covers `EnsurePageFresh` stale rebuild, which calls `RebuildPage`). `StyleClocks_OnInput` via `StyleClocks_SyncInput(self, item)` at: `NativeMenu_HandleProcessMenuOptions` row/page-change block; after a successful L/R setting edit (`ApplySettingEdit(..., &editChanged)`, `editChanged` set only after `changed`); after a handled accept that can change arm/value (`IK_PRESET_APPLY`, row-options resets, `IK_RESET_SECTION_APPLY`, `IK_NAMED_LOAD/OVERWRITE`); and in `ProcessMenuOptions_Hook` after the vanilla original when the cursor moved (Up/Down/wheel/hover), so the slide starts in the same input frame. |
| 2 | Clock struct / readers | `StyleClocks` POD (still zero-init static, no heap): `selMs`, `pageMs`, `armedMs`, `prevRowY`, `fromRowY` (slide start row, added), `pageSerial`. `StyleClocks_ArmedT(now, armed)` returns 0 unarmed, 1 (snap) when armed with no clock, else ease; `StyleClocks_BarY(now, curRowY)` interpolates `fromRowY -> curRowY` by `StyleClocks_SelT` (0 clock / unknown start / NaN -> snap to `curRowY`). `Style_ClockElapsed/EaseOutCubic/ClockT` unchanged (wrap-safe unsigned subtraction, `t = clamp(dt/dur,0,1)`, `1-(1-t)^3`, `dur=0`/`start=0` snap 1.0). |
| 3 | 140 ms selection bar slide | `NativeMenu_DrawPage` prepass computes eased base Y from `StyleClocks_BarY` and passes it to `Style_DrawSelectionBar` (rects only; text/rail unchanged). `StyleClocks_OnInput` sets `fromRowY = prevRowY`, `selMs = now` only for moves `<= 3 * 30 px`; jump `> 3` rows, unknown previous row, page open/push/pop or rebuild sets `selMs = 0` (snap). Text colour switches same frame (no crossfade). |
| 4 | 120 ms page-in | `NativeMenu_DrawPage` computes `pageT = StyleClocks_PageT(now)` (V skin only), `slideBase = (1-pageT)*4` base px, `contentAlpha = pageT`. Passed to `Style_DrawShellChrome` (eyebrow/bundle, title, crumb strip + underline), `DrawMenuRow` (text, markers, group hairline) and footer divider; all colours scaled through `Style_ScaleAlpha` (draw-only helper). Shell/rows/bar slide up 4 base px together; input stays live. SA-classic forces `pageT=1 / slide=0 / alpha=1`. |
| 5 | 90 ms armed confirm fill | `NativeMenu_DrawPage` passes `armedNow` + `armedT = StyleClocks_ArmedT(now, armedNow)` to `Style_DrawSelectionBar`, which blends `vi-selected-bar -> vi-selected-solid` via `Style_BlendColor`. Row text still flips to `vi-text-on-solid` in the same frame (`DrawMenuRow`); armed clock starts on arm (or re-arm after expiry), clears on disarm input; expiry keeps drawing the non-armed translucent bar (snap), no blink. |
| 6 | Zeroed-stat / first-frame safety | All six POD fields zeroed: `selMs/pageMs/armedMs = 0` -> `ClockT` returns 1.0 (full alpha, no slide, bar at current row), `fromRowY < 0` -> snap, `armed && armedMs==0` -> `armedT = 1` solid. Unknown row sentinel `-1` after rebuild/page open snaps and is filled by the next input sync. |
| 7 | One-shot receipt | `if (dbglog_first("NativeMenu.wiring_motion_clocks_style")) dbglog("[NativeMenu] style motion bar_ms=140 page_ms=120 armed_ms=90 clocks=input,page,rebuild");` in the install-success block after the P2 (V5) receipt. Key hashes to `dbglog_first` slot 59, free against all literal keys in `src/**` at build time. Existing receipt keys/formats unchanged. |

## Draw-read-only audit

- Every `g_styleClocks.*` write is inside `StyleClocks_OnPageOpen` / `StyleClocks_OnInput` (lines ~695-742) or one of the writer call sites: `PushPageState`, `PopPageState`, `OpenNativeRoot`, `RebuildPage`, `NativeMenu_HandleProcessMenuOptions` (row-change block, L/R edit, accept), `ProcessMenuOptions_Hook` (input hook wrapper).
- Draw functions (`NativeMenu_DrawPage`, `NativeMenu_DrawAdvRow`, `DrawMenuRow`, `DrawMenuTitle`, `Style_Draw*`) only read `GetTickCount()` + clock fields through `StyleClocks_PageT/BarY/ArmedT/SelT` and `Style_ClockT`/`EaseOutCubic` (`grep -n "StyleClocks_On\\|StyleClocks_SyncInput\\|g_styleClocks\\." src/core/menu_native.cpp` shows no draw-path hits). No clock writes inside draw.

## Hardening / leak pass

- No heap/new/malloc, no new statics except POD fields in `g_styleClocks`; helpers are stack-only.
- Wrap-safe tick math reuses `Style_ClockElapsed` unsigned subtraction; `dur` clamped 0..1000; `Style_ClockT` snaps on `startMs == 0`.
- NaN guards: `Style_ScaleAlpha`, `Style_BlendColor`, `StyleClocks_BarY` (NaN `t`/`y` -> snap), slide/alpha NaN -> 0/1 at the draw call sites, `pageT` NaN -> 1; `Style_DrawSelectionBar` keeps its `rowY` NaN guard and D1 bottom clamp (`baseBot <= 448`).
- `StyleClocks_SyncInput` reads arm state under `__try/__except`, bounds-clamps item index 0..11 (`RowY` clamps to Y=100..430), and is called from hooked input paths under existing SEH fences.
- Layout untouched: 12-slot budget, row pitch 30, row Y 100..430, bar X 36..604, 3 px rail D1 clamp, truncation/marker logic (V2/V4/V5) intact. Page-in slide is bounded to 4 base px (`kStylePageSlideY`) and ends at 0.
- No Config/INI/sprite/render-state writes; CFont snapshot/restore in `DrawStandardMenus_Hook` unchanged; hook SEH unchanged.
- `legacyFaithful` / SA-classic path: motion gated on `UiSkin_IsV()`; non-V gets snap values and zero slide/alpha, `DrawMenuRow` defaults keep the ADV row static.

## Validation

- `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` -> `INFO: No tasks are running which match the specified criteria.` (no wait needed).
- Build attempt 1 (`python tools/fast_build.py --fastest`): exit 1 — shaders 96 up-to-date / 0 failed; `menu_native.obj` compiled clean (fresh 19:11 UTC), then link failed on an unrelated concurrent-lane symbol: `main_hooks.obj : error LNK2019: unresolved external symbol WorldZones_LoadFromConfig ...` (world_zones.cpp referenced by main_hooks.cpp, not yet in `build/skygfx.vcxproj`; outside this lane's write scope).
- Build attempt 2 (retry, `python tools/fast_build.py --fastest`): exit 0. Shaders 0 compiled / 96 up-to-date / 0 failed; MSBuild Release|Win32 incremental OK; 3.61s; output ASI 3,132,416 bytes.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,132,416 bytes, mtime 2026-12-25 19:12:10 UTC, sha256 `e63ce5ec3ce72db019fd1e888e3bacd5bc613c4d55bfcc7ab79a9918e14289dd`.
- ASI string check (byte search): `[NativeMenu] style motion bar_ms=140 page_ms=120 armed_ms=90 clocks=input,page,rebuild` present (1), `NativeMenu.wiring_motion_clocks_style` present (1), existing V5 marker receipt string still present (1).
- ASI/INI not deleted or modified manually; deploy performed by `fast_build.py`.

## Frozen / unchanged

`menu_native.h`, `menu_native_bridge.cpp`, `menu_core.*`, `menu_sections.*`, `menu_internal.h`, `build/skygfx.vcxproj`, hook sites, slot-4 page swap, 12-slot table, input timing/debounce (200 ms), 2 s confirm windows, action/type ids, 8 categories, existing receipts/formats, legacyFaithful untouched. No new user setting; no modal stack; no texture/new hook.

## Risks / follow-up (V9/V11)

- Runtime visual acceptance (bar slide smoothness, page-in fade/slide, armed fill, 640x448 + 1920x1080, alt-tab) not captured here — V9/V11.
- `dbglog_first` slot 59 collision is checked statically against `src/**` literal keys, not runtime-proven; V11 log grep.
- Stale `RebuildPage` resets the page-in clock for rebuild paths (e.g. reset actions) — per plan `OnRebuild` writes page-open clocks; bar itself still snaps.
