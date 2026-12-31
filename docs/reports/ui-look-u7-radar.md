# UI Look U7 — P3 Radar Square Hook (DrawRadarMask)

Date (UTC): 2026-12-25  
Lane: U7 (P3 radar square hook)  
Scope: `src/core/radar_hooks.cpp` (new), `src/core/main_hooks.cpp` (install call only), `build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters`, this report.  
Out of scope (not touched): `menu_native.cpp`, `menu_settings.cpp`, `menu_core.cpp`, `menu_sections.cpp`, `menu_native_bridge.cpp`, `debugmenu_ui.cpp`, `menu_rows.cpp`.

## What was implemented

- New `RadarHooks_Install(void)` in `src/core/radar_hooks.cpp`.
- Install is called once from `InjectDelayedPatches()` in `src/core/main_hooks.cpp` next to `NativeMenu_Install()` (same deferred-hook install site).

### Hook / safety

- Target: `CRadar::DrawRadarMask` @ `0x585700` (SA 1.0 US, gta-reversed `Radar.cpp:1168`).
- Runtime byte-verify gate (fail closed): `VerifySiteBytes(0x585700, {55 8B EC 83 E4 F8 83}, 6, "DrawRadarMask")`.
  - On mismatch/unreadable: no patch installed, one-shot receipt: `[UISkin] radar hook skipped reason=prologue_mismatch` (vanilla untouched).
- Detour: 6-byte `E9 rel32 90` at `0x585700` (instruction-boundary safe; 5-byte JMP would split `and esp,-8` per U1 report).
- Trampoline: one RWX block (VirtualAlloc, process lifetime, never freed; documented) containing the 6 stolen bytes + `E9` back to `0x585706`. Flushed with `FlushInstructionCache`.
- Install receipt (one-shot): `[UISkin] radar hook installed addr=0x585700 len=6 tramp=<ptr>`.
- Install failure receipts: `reason=trampoline_alloc_failed` / `reason=detour_write_failed`.

### Runtime behaviour

- Hook signature: `void __cdecl DrawRadarMask_Hook(void)` (matches `CRadar::DrawRadarMask`).
- Config/preset gate: reads live config (`extern Config *config` via `main_internal.h`). If `!config`, or `config->legacyFaithful != 0`, or `config->uiPreset` is not case-insensitive `"V"` + NUL -> trampoline (vanilla). `legacyFaithful` forces off.
- HUD-only guard (primary, per U1): if `*(unsigned char*)0xBA67A1` (`FrontEndMenuManager.m_bDrawingMap`) != 0 -> trampoline (vanilla). Simple, no menu-active secondary guard.
- V + HUD path: draws a square radar mask by replicating the original render-state setup, then emitting one axis-aligned quad (TRIFAN, 4 verts) covering the radar disc bounding box corners in radar space transformed via `CRadar::TransformRadarPointToScreenSpace` (game fn `0x583480`, disasm-verified ABI: `void __cdecl(out*, in*)` hidden-out style). Uses same mask API as original: `CSprite2d::SetMaskVertices` (`0x7279B0`) + `RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN, CSprite2d::maVertices@0xC80468, 4)` + `CSprite2d::NearScreenZ@0xC80460`. Restores `ALPHATESTFUNCTION` to GREATER (same as original). No circle-fan corner cutouts => full square visible.
- SEH-fenced custom path (`__try/__except`); on fault falls through to trampoline if safe, else restores ALPHATESTFUNCTIONGREATER as last resort.
- No per-frame heap. No per-frame logging. Change-only throttled receipt on mode flip: `[UISkin] radar square mode=on|off`.

## Files changed

- `src/core/radar_hooks.cpp` (new)
- `src/core/main_hooks.cpp` (add `RadarHooks_Install()` extern+call next to `NativeMenu_Install()`)
- `build/skygfx.vcxproj` (added `ClCompile ..\src\core\radar_hooks.cpp` near `main_hooks.cpp`)
- `build/skygfx.vcxproj.filters` (added `ClCompile ..\src\core\radar_hooks.cpp`)
- `docs/reports/ui-look-u7-radar.md` (this report)

## Validation

- `tasklist | grep -i gta_sa`: no gta_sa running.
- `df -h /e`: `E:` 112G size, 108G used, 3.4G avail (97%).
- Build command: `python tools/fast_build.py --fastest` (run twice). Build **FAILED** overall, but only due to out-of-scope `menu_native.cpp` errors (other active lanes U3/U4/U5/V6). No errors from `radar_hooks.cpp`.

Out-of-scope errors (verbatim, from build):

```
C:\Dev\shaisse_hub\skygfx_plus\src\core\menu_native.cpp(3124,8): error C3861: 'NativeMenu_RowHiddenBySkinKey': identifier not found [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
C:\Dev\shaisse_hub\skygfx_plus\src\core\menu_native.cpp(3198,6): error C3861: 'NativeMenu_RowHiddenBySkinKey': identifier not found [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
C:\Dev\shaisse_hub\skygfx_plus\src\core\menu_native.cpp(4255,2): error C3861: 'NativeMenu_SkinReceiptMaybe': identifier not found [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
```

Proof radar_hooks.cpp compiled cleanly:
- `build/obj/Release/radar_hooks.obj` exists (102,553 bytes, 2026-12-25 18:14 local; compiled during failed overall build).
- No `radar_hooks.cpp` errors in either build run.

Deployed ASI (NOT updated by this lane because overall build failed on out-of-scope menu_native.cpp):
- Path: `E:\games\gtasa_skygfx_plus\skygfx.asi`
- Bytes: 3,073,024
- mtime UTC: 2026-12-25 18:09:50 UTC
- sha256: `5f04120bc95bb1303222d9a60691059cfd229f59edd2708d5b79e792792b4ad0`
- Contains `radar hook` / `radar square` strings: **no** (pre-existing ASI; expected since no successful deploy)

## Notes / hardening

- No per-frame heap allocation; trampoline is one-time process-lifetime RWX block.
- No per-frame logging; only change-only throttled mode receipt + one-shot install/skip receipts.
- SEH fences around config reads, HUD guard, custom draw path, and fallback.
- Null-safe config access; `legacyFaithful` treated as off.
- Hook is installed only after runtime byte-verify passes; mismatch keeps vanilla.
- Did not touch U3/U4/U5/V6-owned menu files.

Fix type: native-menu | Duration: 2026-12-25 18:10:00Z - 2026-12-25 18:18:00Z (approx) | Files: src/core/radar_hooks.cpp, src/core/main_hooks.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/ui-look-u7-radar.md
