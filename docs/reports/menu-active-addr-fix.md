# Menu Active Address Fix

## Bug
`CMenuManager__m_bMenuActive` was mapped to `0xBA67AC`, which is actually `m_fMapZoom` (float) in `CMenuManager` (base `0xBA6748`). Reading/writing it as a bool produced wrong menu-state detection.

## Evidence (exe)
- `CMenuManager` base: `0xBA6748`
- `m_bMenuActive` offset: `+0x5C` -> `0xBA67A4`
- Exe store (only match): `C6 05 A4 67 BA 00 01` = `mov byte ptr [0xBA67A4], 1`

## Fix
- `src/rw/gta.cpp`: changed definition from `*(bool*)(0xBA67AC)` to `*(bool*)(0xBA67A4)` with evidence comment.
- `src/core/crashhandler.cpp`: updated stale address comment `0xBA67AC` -> `0xBA67A4` (no logic change).

## Scope / hardening
- No allocation/refcount introduced (plain bool reference to game memory).
- No logic changes; only address/comment correction.
- Consumers unchanged (read-only): `IsGameInMenuOrPaused()` (`src/render/postfx_state.cpp:90-92`), crash hang menu check (`src/core/crashhandler.cpp:1232`), WF receipt log (`src/render/postfx_wfreceipt.cpp:306`).

## Remaining `0xBA67AC` references in `src/`
- `src/rw/gta.cpp:34` — explanatory comment only (notes that `0xBA67AC` is `m_fMapZoom`). No code uses it as the menu-active address.
