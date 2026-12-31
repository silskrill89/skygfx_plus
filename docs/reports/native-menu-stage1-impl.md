# Native menu Stage 1 implementation

Date (UTC): 2026-12-25  
Scope: Stage 1 only (pause-menu row opens existing ImGui overlay). No Stage 2/3, no D3D9 hook.

## What was implemented

- New TU `src/core/menu_native.cpp` + `src/core/menu_native.h`.
- Installs Stage 1 in `NativeMenu_Install()` (called once from `InjectDelayedPatches` in `src/core/main_hooks.cpp`, before `installMenu()`).
- Pause menu screen 41 (`FET_PAU`, inline at `0x8CE008 + 41*0xE2 = 0x8D043A`, stride `0xE2`, item `0x12`) is edited in place:
  - verifies title `FET_PAU`, items 0..6 non-zero action, slots 7..11 zero action;
  - backs up original item 6 and item 7;
  - moves original item 6 (`FEP_QUI`, Back/Quit, act 34/TI_ENTER target 35, 320,280 align3) to slot 7 with explicit coords `X=320,Y=350`;
  - writes item 6 as SkyGFX row: `action=100`, name empty (`\0`, vanilla skips empty-name draw per `MenuManager_Draw.cpp`), `type=11 (TI_ENTER)`, `target=0`, `X=320,Y=320`, `align=3 (CENTER)`;
  - slots 8..11 remain zero terminators.

## Hooks / offsets (byte-verified before patch)

| Hook | Site VA | Expected bytes (verified before patch) | Expected target / resume | Method | Purpose |
|---|---:|---|---|---|---|
| DrawStandardMenus call-site wrap | `0x57BA58` | `E8 43 DA FF FF` | target resolves to `0x5794A0` (DrawStandardMenus) | verify bytes + target, rewrite rel32 to `DrawStandardMenus_Hook` (no entry trampoline; original `0x5794A0` called directly as `__thiscall(void*,int)`) | After original draw, if screen==41 and item 6 action==100, draw `SkyGFX+` with CFont at StretchX/Y (FONT_MENU, scale 0.7/1.0, edge 2, drop black, center, selected `172,203,241,255` / normal `74,90,107,255`). |
| ProcessMenuOptions intercept | `0x576FE0` | `8B 44 24 0C 53` (`mov eax,[esp+0Ch]; push ebx`) | trampoline copies 5 bytes then `JMP 0x576FE5` | verify bytes, build RWX trampoline (VirtualAlloc), then `InjectHook(0x576FE0, ProcessMenuOptions_Hook, PATCH_JUMP)` | On screen 41, item 6, action 100, `acceptPressed!=0`: set `config->debugMenuOpen=1` (opens existing ImGui overlay) and return; if overlay already open swallow accept; otherwise call original trampoline. |

Not installed (Stage 1 not needed): `SwitchToNewScreen` `0x573680` detour (no page swap). No D3D9 hook.

## Safety / discipline

- Every hook site is byte-verified with `VerifySiteBytes`/`SafeReadableSpan` (same pattern as `main_hooks.cpp`) before any patch; draw hook also validates resolved call target is `0x5794A0`.
- Table is prechecked before mutation; backups of item 6/7 kept (`s_backupItem6/7`), restore helper present.
- Install order avoids dirty state on failure: verify table -> install draw hook -> build trampoline + install process hook -> apply table edit only if both hooks installed. On failure, table is not mutated (and draw hook is inert without action==100); failure receipt logged.
- Bounded one-shot receipts:
  - success: `[NativeMenu] stage1 installed hooks=2 row=1 (draw=0x57BA58 proc=0x576FE0 screen=41 item=6 action=100)`
  - failure: `[NativeMenu] stage1 FAILED: ...` (table precheck / draw/proc/row / SEH)
- All detours SEH-fenced (`__try/__except` around hook bodies and install). No allocations except one 16-byte RWX trampoline for ProcessMenuOptions; no COM refs.
- No-op when config/menu state not ready: null checks on `self`/`config`; action/screen/item checks gate behavior; empty row name prevents GXT lookups.

## Notes / runtime caveat

- Plan evidence was verified against `E:\games\gtasa_skygfx_plus\gta_sa.exe` (timestamp `0x427101CA`). The on-disk PE has unusual section/raw layout (includes HOODLUM section / packed layout), so a raw VA-to-file-offset read is not a reliable check of in-memory bytes. Runtime install relies on in-memory byte verification and will bail cleanly with a receipt if bytes do not match.
- `CMenuManager__m_bMenuActive` in `src/rw/gta.cpp` is already `0xBA67A4` in this tree (plan noted a stale doc value); not modified (out of scope).

## Files changed

- `src/core/menu_native.cpp` (new)
- `src/core/menu_native.h` (new)
- `src/core/main_hooks.cpp` (hook install call only)
- `build/skygfx.vcxproj` (added new .cpp/.h entries)

## Validation

- `tasklist | grep -i gta_sa` => no running gta_sa.
- `python tools/fast_build.py --fastest` => success (incremental), `0 compiled, 96 up-to-date, 0 failed` shaders; MSBuild Release|Win32 produced `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,959,360 bytes); deploy up-to-date. Build summary 6.25s.
- No runtime test available (no game run requested/possible here).

## Diff summary

- Added self-contained Stage 1 native-menu integration TU with byte-verified draw call-site wrap (`0x57BA58`) and ProcessMenuOptions detour (`0x576FE0`), pause-menu row insertion (screen 41 item 6 action 100), and debug-log receipts.
- Wired one-shot install call in `InjectDelayedPatches`.
- Registered new source/header in vcxproj.

Fix type: native-menu | Duration: 2026-12-25T14:20:00Z-2026-12-25T14:27:23Z | Files: src/core/menu_native.cpp, src/core/menu_native.h, src/core/main_hooks.cpp, build/skygfx.vcxproj, docs/reports/native-menu-stage1-impl.md
