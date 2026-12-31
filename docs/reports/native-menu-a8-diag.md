# Agent A8 — Diagnostics page + noise preview strategy (ch 79)

Landed: Tools & Config -> `Diagnostics` hub with read-only paginated pages
(Effective summary, Subsystem state, Forward+ stats, Profiler, Noise & preview)
and noise tile status / regenerate / overlay preview actions. Native-only; no
overlay/ImGui code touched, no new textures/sprites, no writes in draw.

## Changes by file

- `src/core/menu_native.cpp`
  - New item kinds `IK_OPEN_DIAG`, `IK_DIAG_OPEN`, `IK_DIAG_NOISE_REGEN` (appended
    after existing values; existing action types/values untouched), `PT_DIAG`
    page type + `DiagPageId` sub-pages in `PageState.cat`.
  - Tools & Config: `Diagnostics` entry (after `Info`).
  - `BuildDiagItems` / `BuildDiagHubItems` / `BuildDiagTextPage` /
    `WrapDiagText` / `BuildDiagNoiseItems`: bounded stack line table
    (`24 x 64`), word-boundary wrap at 60 chars, one metric per row, paginated
    10/More + Back; noise page shows
    `Noise tile: <N>x<N> (resident|MISSING)`, `Quality: q=<0..3> res=<N>px`,
    `Preview: overlay-only (no native image)`, `Regenerate noise`, and
    `Open overlay (noise preview)` (existing `IK_OPEN_OVERLAY` path).
  - Accept handling: `IK_DIAG_OPEN` pushes sub-page; `IK_DIAG_NOISE_REGEN`
    calls bridge regen under SEH, emits
    `[NativeMenu] diag noise q=<0..3> size=<n> ok=0|1`, rebuilds page; read-only
    text rows (`IK_MESSAGE`) consume Accept with no action; overlay only via
    the offered noise-page action. Back pops to hub/Tools.
  - Receipts on page build (throttled `NativeMenu.diag_page`):
    `[NativeMenu] diag page=hub|effective|subsystem|forward|profiler|noise`.
  - Crumbs/titles for `PT_DIAG` sub-pages. No per-frame logs, no writes in draw.
- `src/core/menu_native_bridge.cpp`
  - `NativeBridge_DiagSubsystemText`, `NativeBridge_DiagForwardPlusText`
    (SEH wrappers over menu_sections builders),
    `NativeBridge_DiagProfilerText` (`PfFrameInfo` / `PfNotesSnapshot`, off
    state, bounded note lines), `NativeBridge_DiagNoiseStatus`
    (size/resident/quality clamp 0..3), `NativeBridge_RegenerateNoise`
    (clamps q, maps q<=0 32 / 1 128 / 2 512 / else 1024, guards RW-ready via
    `d3d9device` before calling `GenerateUtilityTexture`, re-reads
    `g_CurrentNoiseSize`/`g_pUtilityNoise`, SEH-fenced, null-safe; returns
    q/size/ok). No Release, no other texture create/destroy.
- `src/core/menu_native.h`
  - C-linkage declarations for `MenuBuildDiagSubsystemText`,
    `MenuBuildDiagForwardPlusText` and the five `NativeBridge_Diag*` /
    `NativeBridge_RegenerateNoise` accessors (out-size/null guarded, bounded).
- `src/core/menu_sections.cpp`
  - Added `extern void IniPathForSlot(...)` and two read-only text builders
    reusing A7's `AppendEffLine` / name helpers: subsystem state (pipeline,
    pipes, filter stored/effective, grade/preset/mode/config, state/cloud
    bits, water, forward+, profiler/envmap, active INI path via stack
    `MAX_PATH`), Forward+ stats (splits `ForwardPlus_StatsText` on `|` into
    one metric per line; explicit OFF lines). Null config -> `config
    unavailable`. Bounded, NUL-terminated, no heap.

## Test-by-inspection (ch 79 step 7)

- q 0..3: regen maps 32/128/512/1024, clamps q to 0..3 for receipt, `ok`
  reflects a non-null resident tile.
- Missing texture: `g_pUtilityNoise == NULL` -> `(MISSING)`, ok=0 after
  failed regen; status re-read after every regen.
- Overlay fallback: `Open overlay (noise preview)` uses existing
  `IK_OPEN_OVERLAY` (sets `debugMenuOpen`, normal non-Back/stale restore
  path). Text pages offer no overlay accept; msg rows consume Accept.
- Forward+ on/off: on splits `ForwardPlus_StatsText`; off shows
  `Forward+ is OFF (forwardPlusEnable=0)` + enable hint.
- Profiler off: `profiler enable=0 gpuTimers=0` + `Profiler is OFF ...`;
  frame/notes only queried when enabled.
- Null config: all four text pages render `config unavailable`; noise page
  still shows tile state (bridge avoids config); no crash paths (all calls
  null/out-size/index guarded, SEH-fenced).

## Validation

- `tasklist` (git-bash filtered): `no gta_sa.exe running` before/after build.
- `python tools/fast_build.py --fastest` (exit 0): 96 shaders up-to-date, 0
  failed; MSBuild incremental success; ASI deployed.
- Deployed: `E:\games\gtasa_skygfx_plus\skygfx.asi`, 3,026,944 bytes,
  mtime 2026-12-25 16:41:20 UTC (prior 3,014,656 bytes).
- String grep in deployed ASI: `[NativeMenu] diag page`, `[NativeMenu] diag noise`,
  `Regenerate noise`, `Open overlay (noise preview)` present.
- Build log grep: no warnings/errors in touched TUs.
- Skips: no `--check-shaders` (shaders unchanged, per ch 79 validation);
  runtime/in-game screens not exercised (static inspection only).

## Rollback

Remove `Diagnostics` Tools entry + `PT_DIAG`/diag item kinds, the diag
builders/accept handlers, and the five `NativeBridge_Diag*`/`RegenerateNoise`
accessors plus menu_sections builders. No default/INI changes; no existing
action-type values or receipts changed.

Fix type: native-menu | Duration: 2026-12-25 16:39-16:41 UTC | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, src/core/menu_native.h, src/core/menu_sections.cpp, docs/reports/native-menu-a8-diag.md
